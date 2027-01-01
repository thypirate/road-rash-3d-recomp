/* Road Rash 3D: smooth riders, a part of Smooth Motion (src/rr3d_smooth.c).
 *
 * The game moves riders and people on foot by clips: lists of poses, one pose for every 10 to 30 ticks. It can blend two
 * poses, but does so only for the finest model. All others jump from pose to pose. While a rider leans, the pose of the
 * clip follows the lean in whole poses, about 3 degrees apart. And a new clip, or the same clip for the other side,
 * starts at once: a hand or the head can turn 30 degrees from one picture to the next.
 *
 * Three changes, all of them in what is shown:
 *   - every model blends two poses, and the blend from one clip to the next also uses the time inside a pose;
 *   - a leaning rider follows the lean between the poses too, softly: the lean can jump, and the first poses are 14
 *     degrees apart;
 *   - after a jump, the difference to the pose shown before fades out in 0.16 seconds. The new clip keeps its time.
 * The hooks change registers while the game works out a pose, and then the parts of the finished pose.
 *
 * The race must not see them. So the game first works out its own pose, without the changes, and that is put back as
 * soon as the picture is drawn, before the race goes on. One thing leaves the pose earlier: the box for collisions of a
 * person who is not on a bike. The game makes it from the body and its place while it prepares the picture. For them
 * these two stay as they are, and only head, arms and legs are smooth. */
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "rr3d_smooth.h"

#define RACE_CLOCK 0x8010F648u

/* The animation records. */
#define RECORDS 0x800D9658u
#define RECORD_SIZE 2392u
#define RECORD_COUNT 23u
#define R_OBJECT 0u
#define R_EVENTS 4u
#define R_EVENT 12u      /* number of the event that runs; an event has 12 bytes: clip, kind, flags, ... */
#define R_POSE 16u       /* number of the pose in the clip */
#define R_POSE_TICKS 24u /* ticks for one pose */
#define R_REST 32u       /* ticks since this pose began */
#define R_CLIP 40u
#define R_PARTS 2044u    /* bit mask of the parts that this model has; all bits are set for a bike */
#define CLIP_POSES 16u
#define KIND_HOLD 1u     /* the clip up to a pose; also used for the lean */
#define KIND_BLEND 4u    /* from one clip to the next */
#define EVENT_BLEND_POSES 4u
#define EVENT_FLAGS 2u
#define DONE 0x20u       /* a flag: this pose stands still and is worked out already */

/* An object, here a rider or a bike. */
#define O_PARTS 4u       /* its parts, 24 bytes each: a pointer, then the rotation (3 x 3, 4096 = 1.0) */
#define O_OFFSET 32u     /* three half-words: place of the body */
#define O_PARENT 52u     /* the bike it sits on */
#define O_KIND 84u       /* + 8: its versions, the finest first; each begins with its model */
#define MODEL_PARTS 24u  /* how many parts a model has */
#define O_STATE 524u     /* 18 to 20 = leaning */
#define O_BIKE 588u
#define B_LEAN 684u      /* 65536 = as far as it goes */

#define PARTS 17u
#define BODY 0u
#define FADE_TICKS 48
#define LEAN_PULL 0.35   /* a damped spring: 0.1 seconds behind a steady lean, without swinging over */
#define ONE 4096.0
#define SAME_TURN 0.5    /* cosine of half the angle: a part that turned by more than 120 degrees does not fade */
#define FAR_OFFSET 2000

typedef struct { double w, x, y, z; } Turn;
typedef struct {
    uint32_t object, parent;
    uint32_t picture;    /* the last picture with this rider */
    int32_t clock;       /* the time that it showed */
    uint32_t key, key_now; /* clip, kind, side and event: in that picture, in this one */
    int32_t pose, pose_now;
    int16_t shown[PARTS][9], offset[3]; /* its parts; all 0 = the model did not have this part */
    int fading;
    int32_t fade_from;   /* clock at the picture before the jump */
    uint32_t fade_parts;
    Turn away[PARTS];
    double away_offset[3];
    int leaning;
    double lean, lean_speed; /* pose number, below 0 = the other side; poses for a picture */
    uint32_t lean_clip;
    uint32_t worked_out; /* the picture for which the game worked out a pose */
    int leaned;          /* that pose followed the lean */
    int kept;            /* the game's own pose, to put back: */
    uint32_t kept_object, kept_mask, event;
    uint8_t event_flags;
    int16_t own[PARTS][9], own_offset[3];
} Rider;

static Rider s_rider[RECORD_COUNT];
static uint32_t s_picture = 2;
static int32_t s_clock;
static int s_own; /* the game works out its own pose */
static atomic_ullong s_fades; /* the debug server reads it on another thread */

static uint32_t rd(uint32_t a) { return psx_mod_read_word(a); }
static int32_t half(uint32_t a) { return (int16_t)psx_mod_read_half(a); }
static uint32_t event_of(uint32_t record) { return rd(record + R_EVENTS) + rd(record + R_EVENT) * 12u; }
static Rider* rider_of(uint32_t record) {
    const uint32_t from = record - RECORDS;
    return from < RECORD_SIZE * RECORD_COUNT ? &s_rider[from / RECORD_SIZE] : 0;
}
/* The parts of an object that move. A bike has only 5, and the list of its rider comes right behind them: what is put back
 * there can undo a change of the rider's model, and the game then draws parts that do not exist, until it stops. */
static uint32_t parts_of(uint32_t record, uint32_t object) {
    const uint32_t finest = rd(rd(rd(object + O_KIND) + 8u)), count = psx_mod_read_half(finest + MODEL_PARTS);
    return rd(record + R_PARTS) & ((1u << (count < PARTS ? count : PARTS)) - 1u);
}
static int smooth(const Rider* r) { return r && !s_own && rr3d_smooth_active(); }
static double limit(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- turns ---- */

static Turn normal(Turn q) {
    const double n = sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    q.w /= n; q.x /= n; q.y /= n; q.z /= n;
    return q;
}
static Turn times(Turn a, Turn b) {
    return (Turn){a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                  a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}
/* 0 = this is not a rotation (a scaled or mirrored part): leave it alone */
static int turn_of(const int16_t m[9], Turn* q) {
    double a[9];
    for (int k = 0; k < 9; k++) a[k] = m[k] / ONE;
    const double size = a[0] * (a[4] * a[8] - a[5] * a[7]) - a[1] * (a[3] * a[8] - a[5] * a[6]) +
                        a[2] * (a[3] * a[7] - a[4] * a[6]);
    if (size < 0.9 || size > 1.1) return 0;
    const double t = a[0] + a[4] + a[8];
    if (t > 0) *q = (Turn){1 + t, a[7] - a[5], a[2] - a[6], a[3] - a[1]};
    else if (a[0] >= a[4] && a[0] >= a[8]) *q = (Turn){a[7] - a[5], 1 + a[0] - a[4] - a[8], a[1] + a[3], a[2] + a[6]};
    else if (a[4] >= a[8]) *q = (Turn){a[2] - a[6], a[1] + a[3], 1 - a[0] + a[4] - a[8], a[5] + a[7]};
    else *q = (Turn){a[3] - a[1], a[2] + a[6], a[5] + a[7], 1 - a[0] - a[4] + a[8]};
    *q = normal(*q);
    return 1;
}
static void matrix_of(Turn q, int16_t m[9]) {
    const double a[9] = {
        1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y - q.w * q.z),     2 * (q.x * q.z + q.w * q.y),
        2 * (q.x * q.y + q.w * q.z),     1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z - q.w * q.x),
        2 * (q.x * q.z - q.w * q.y),     2 * (q.y * q.z + q.w * q.x),     1 - 2 * (q.x * q.x + q.y * q.y)};
    for (int k = 0; k < 9; k++) m[k] = (int16_t)lround(a[k] * ONE);
}

/* ---- the game's own pose ---- */

static void read_part(uint32_t parts, uint32_t j, int16_t m[9]) {
    uint32_t w[5];
    for (uint32_t i = 0; i < 5; i++) w[i] = rd(parts + j * 24u + 4u + i * 4u);
    memcpy(m, w, 18);
}
static void write_part(uint32_t parts, uint32_t j, const int16_t m[9]) {
    uint32_t w[5];
    const uint32_t a = parts + j * 24u + 4u;
    w[4] = rd(a + 16u); /* its second half is not part of the rotation */
    memcpy(w, m, 18);
    for (uint32_t i = 0; i < 5; i++) psx_mod_write_word(a + i * 4u, w[i]);
}
static void read_offset(uint32_t object, int16_t v[3]) {
    for (uint32_t i = 0; i < 3; i++) v[i] = (int16_t)half(object + O_OFFSET + i * 2u);
}
static void write_offset(uint32_t object, const int16_t v[3]) {
    const uint32_t a = object + O_OFFSET;
    psx_mod_write_word(a, (uint32_t)(uint16_t)v[0] | (uint32_t)(uint16_t)v[1] << 16);
    psx_mod_write_word(a + 4u, (rd(a + 4u) & 0xFFFF0000u) | (uint16_t)v[2]);
}

/* 0x80091928, the pose of one record: $a0 */
static void begin_pose(struct CPUState* cpu, uint32_t a) {
    const uint32_t record = cpu->gpr[4];
    Rider* const r = rider_of(record);
    if (!smooth(r)) return;
    s_own = 1;
    (void)psx_mod_call_guest_uncharged(cpu, a, cpu->gpr[31], record, 0, 0, 0, 0, 0);
    s_own = 0;
    const uint32_t object = rd(record + R_OBJECT), parts = rd(object + O_PARTS);
    r->kept = 1;
    r->kept_object = object;
    r->kept_mask = parts_of(record, object);
    for (uint32_t j = 0; j < PARTS; j++)
        if (r->kept_mask >> j & 1u) read_part(parts, j, r->own[j]);
    read_offset(object, r->own_offset);
    /* The picture needs a pose that stands still, too: it may still fade. */
    r->event = event_of(record);
    r->event_flags = psx_mod_read_byte(r->event + EVENT_FLAGS);
    psx_mod_write_byte(r->event + EVENT_FLAGS, (uint8_t)(r->event_flags & ~DONE));
}
void rr3d_riders_drawn(void) {
    for (uint32_t i = 0; i < RECORD_COUNT; i++) {
        Rider* const r = &s_rider[i];
        const int kept = r->kept;
        r->kept = 0;
        if (!kept || rd(RECORDS + i * RECORD_SIZE + R_OBJECT) != r->kept_object) continue; /* gone: not its memory */
        const uint32_t parts = rd(r->kept_object + O_PARTS);
        for (uint32_t j = 0; j < PARTS; j++)
            if (r->kept_mask >> j & 1u) write_part(parts, j, r->own[j]);
        write_offset(r->kept_object, r->own_offset);
    }
}

/* ---- the pose of a picture ---- */

/* What runs now. MIRRORED: the side that is shown. */
static void note_event(uint32_t record, Rider* r, int mirrored) {
    const uint32_t event = event_of(record);
    r->key_now = rd(record + R_EVENT) << 24 | (uint32_t)mirrored << 16 | (uint32_t)psx_mod_read_byte(event + 1u) << 8 |
                 psx_mod_read_byte(event);
    r->pose_now = (int32_t)rd(record + R_POSE);
}

/* The rider leans: the pose number with its fraction goes to LEAN, at most one pose for a picture (the game: two for a
 * race step). */
static int follow_lean(uint32_t record, Rider* r) {
    const uint32_t object = rd(record + R_OBJECT), event = event_of(record), clip = rd(record + R_CLIP);
    r->leaned = 0;
    if (psx_mod_read_byte(event + 1u) != KIND_HOLD) return 0;
    const uint32_t bike = rd(object + O_BIKE);
    if (psx_mod_read_half(object + O_STATE) - 18u > 2u || !bike || !clip || (int32_t)rd(bike + B_LEAN) <= 0) return 0;
    const double last = (double)psx_mod_read_half(clip + CLIP_POSES) - 1;
    const int mirrored = psx_mod_read_byte(event + 2u) & 1;
    const double game = (mirrored ? 1 : -1) * (double)(int32_t)rd(record + R_POSE);
    if (last < 1) return 0;
    const double wanted = (mirrored ? 1 : -1) * limit(rr3d_shown_word(bike + B_LEAN) / 65536.0, 0, 1) * last;
    if (!r->leaning || r->lean_clip != clip || r->object != object || r->picture + 1u < s_picture) {
        r->lean = limit(wanted, game - 1, game + 1);
        r->lean_speed = 0;
    } else if (s_clock != r->clock) { /* not in the pause menu */
        r->lean_speed += LEAN_PULL * (LEAN_PULL * (wanted - r->lean) - 2 * r->lean_speed);
        r->lean_speed = limit(r->lean_speed, -1, 1);
        r->lean += r->lean_speed;
    }
    r->lean = limit(r->lean, -last, last);
    r->leaning = r->leaned = 1;
    r->lean_clip = clip;
    return 1;
}

/* 0x8009269C, a pose is read from the clip: $s6 = its number, $a0 = the record */
static void read_pose(struct CPUState* cpu, uint32_t a) {
    (void)a;
    Rider* const r = rider_of(cpu->gpr[4]);
    if (!smooth(r)) return;
    if (follow_lean(cpu->gpr[4], r)) cpu->gpr[22] = (uint32_t)floor(fabs(r->lean));
    else r->leaning = 0;
    note_event(cpu->gpr[4], r, r->leaned ? r->lean > 0 : psx_mod_read_byte(event_of(cpu->gpr[4]) + 2u) & 1);
}
/* 0x80090E78, before the parts are worked out: $s6 = the record, $s2 = the way to the next pose (65536 = all of it),
 * $s7 = mirrored */
static void blend_pose(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const uint32_t record = cpu->gpr[22];
    Rider* const r = rider_of(record);
    if (!smooth(r)) return;
    r->worked_out = s_picture;
    if (r->leaned) {
        const double pose = fabs(r->lean);
        cpu->gpr[18] = (uint32_t)((pose - floor(pose)) * 65535.0);
        cpu->gpr[23] = r->lean > 0;
        return;
    }
    const int32_t ticks = (int32_t)rd(record + R_POSE_TICKS);
    if (ticks > 0) cpu->gpr[18] = (uint32_t)(limit((double)(int32_t)rd(record + R_REST) / ticks, 0, 1) * 65535.0);
}
/* 0x80090BBC, from one clip to the next: $s2 = the record, $s5 = the way (65536 = all of it), in whole poses */
static void blend_clips(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const uint32_t record = cpu->gpr[18];
    Rider* const r = rider_of(record);
    if (!smooth(r)) return;
    r->worked_out = s_picture;
    r->leaning = r->leaned = 0;
    note_event(record, r, 0);
    const int32_t poses = half(event_of(record) + EVENT_BLEND_POSES);
    const int32_t ticks = (int32_t)rd(record + R_POSE_TICKS);
    if (poses <= 0 || ticks <= 0) return;
    const double way = ((int32_t)rd(record + R_POSE) + limit((double)(int32_t)rd(record + R_REST) / ticks, 0, 1)) / poses;
    cpu->gpr[21] = (uint32_t)(limit(way, 0, 1) * 65536.0);
}

/* LEFT = 1: the whole turn, 0: none of it */
static Turn some_of(Turn q, double left) {
    if (q.w < 0) q = (Turn){-q.w, -q.x, -q.y, -q.z};
    const double angle = acos(limit(q.w, -1, 1)), s = sin(angle);
    if (s < 1e-6) return (Turn){1, 0, 0, 0};
    const double k = sin(angle * left) / s;
    return (Turn){cos(angle * left), q.x * k, q.y * k, q.z * k};
}
static void start_fade(Rider* r, uint32_t mask, int16_t now[PARTS][9], const int16_t offset[3]) {
    r->fade_parts = 0;
    for (uint32_t j = 0; j < PARTS; j++) {
        Turn before, here;
        if (!(mask >> j & 1u) || !turn_of(r->shown[j], &before) || !turn_of(now[j], &here)) continue;
        r->away[j] = times(before, (Turn){here.w, -here.x, -here.y, -here.z});
        if (fabs(r->away[j].w) >= SAME_TURN) r->fade_parts |= 1u << j;
    }
    if (!r->parent) r->fade_parts &= ~(1u << BODY);
    int far = 0;
    for (int i = 0; i < 3; i++) {
        r->away_offset[i] = (double)r->offset[i] - offset[i];
        far |= fabs(r->away_offset[i]) > FAR_OFFSET;
    }
    if (far || !r->parent) memset(r->away_offset, 0, sizeof r->away_offset);
    r->fading = 1;
    r->fade_from = r->clock;
    s_fades++;
}

/* 0x80091BEC, a record is done: $s0. Its clip may have moved on already; the pose of this picture is still there. */
static void finish(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const uint32_t record = cpu->gpr[16];
    Rider* const r = rider_of(record);
    if (!smooth(r)) return;
    if (r->kept) psx_mod_write_byte(r->event + EVENT_FLAGS, r->event_flags);
    if (r->worked_out != s_picture) return;
    const uint32_t object = rd(record + R_OBJECT), parts = rd(object + O_PARTS), parent = rd(object + O_PARENT);
    const uint32_t mask = parts_of(record, object);
    int16_t now[PARTS][9] = {{0}}, offset[3];
    for (uint32_t j = 0; j < PARTS; j++)
        if (mask >> j & 1u) read_part(parts, j, now[j]);
    read_offset(object, offset);
    if (!parent) { /* on foot: BODY and place are the game's own */
        memcpy(now[BODY], r->own[BODY], sizeof now[BODY]);
        memcpy(offset, r->own_offset, sizeof offset);
        write_part(parts, BODY, now[BODY]);
        write_offset(object, offset);
    }

    if (r->object != object || r->parent != parent || r->picture + 1u != s_picture || r->clock > s_clock) r->fading = 0;
    else if (r->key != r->key_now || (!r->leaned && r->pose_now + 1 < r->pose)) start_fade(r, mask, now, offset);

    const double over = r->fading ? (double)(s_clock - r->fade_from) / FADE_TICKS : 1;
    if (over >= 1) r->fading = 0;
    else {
        const double left = (1 - over) * (1 - over) * (1 + 2 * over);
        for (uint32_t j = 0; j < PARTS; j++) {
            Turn here;
            if (!((mask & r->fade_parts) >> j & 1u) || !turn_of(now[j], &here)) continue;
            matrix_of(normal(times(some_of(r->away[j], left), here)), now[j]);
            write_part(parts, j, now[j]);
        }
        for (int i = 0; i < 3; i++) offset[i] = (int16_t)lround(offset[i] + r->away_offset[i] * left);
        write_offset(object, offset);
    }
    r->object = object;
    r->parent = parent;
    r->picture = s_picture;
    r->clock = s_clock;
    r->key = r->key_now;
    r->pose = r->pose_now;
    memcpy(r->shown, now, sizeof now);
    memcpy(r->offset, offset, sizeof offset);
}

/* ---- */

/* 0x80091B98: the riders of the next picture. RACE_CLOCK holds the time that this picture shows. */
void rr3d_riders_picture(void) {
    rr3d_riders_drawn();
    s_picture++;
    s_clock = (int32_t)rd(RACE_CLOCK);
}
void rr3d_riders_forget(void) {
    memset(s_rider, 0, sizeof s_rider);
    s_picture = 2; /* so that no rider was in the picture before */
}
unsigned long long rr3d_riders_fades(void) { return s_fades; }
void rr3d_riders_register(const char* id) {
    (void)psx_mod_register_function_entry_plugin(id, 0x80091928u, begin_pose);
    (void)psx_mod_register_instruction_plugin(id, 0x8009269Cu, 0x26D40001u, read_pose);
    (void)psx_mod_register_instruction_plugin(id, 0x80090E78u, 0x8EC40000u, blend_pose);
    (void)psx_mod_register_instruction_plugin(id, 0x80090BBCu, 0x3C110001u, blend_clips);
    (void)psx_mod_register_instruction_plugin(id, 0x80091BECu, 0x26310001u, finish);
}
