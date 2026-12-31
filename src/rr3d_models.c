/* Road Rash 3D: Distant Models (rr3d.enhancement.distant-models).
 *
 * Bikes, riders and people on foot have three or four versions of their model. All versions are always in memory. The
 * game compares the distance of an object with a table of limits and takes a coarser version early: the coarsest bike
 * from about 16 m, the coarsest rider from about 21 m. "Detailed" writes other limits into three of these tables.
 *
 * The finest versions cannot be used everywhere: their coordinates are 16 times finer, and beyond about 2,000 units the
 * calculation overflows. The game then draws riders in the sky and stops. So the finest version is used up to 1,536
 * units (25 m), then the best version with plain coordinates up to 3,500 units (57 m), then the coarsest, as in the
 * game: that far away the better one is hard to see and takes nearly half of the extra time.
 *
 * Traffic cars are different: their finest version has only 39 faces, the coarsest is a flat picture of 2. They keep
 * the finest one at every distance. So that nothing overflows, a far car is drawn with a matrix and a position that are
 * 16 times smaller: the picture is the same, and the lost accuracy is far below a pixel at that distance.
 *
 * The road and the land beside it come in pieces with two versions too. The detailed one has the roofs, the signs and
 * the coloured trees; the coarse one lacks them. The game takes the detailed version only up to 9,600 units (157 m) and
 * for the three nearest pieces, so whole streets pop in. "Detailed" takes it for every piece in view. The textures of
 * the detailed version have only five places in video memory. They go to the nearest pieces; a piece that gets none
 * stays coarse.
 *
 * More faces need more drawing memory, a ring of 103,948 bytes. When one picture comes close to that, the farthest
 * piece of the road becomes coarse, then the next one. If three are left and that is not enough, the limits of the game
 * come back until there is room again. This is drawing only: the race does not use the tables. */
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "rr3d.models"

#define FINEST_TO 1536
#define SECOND_BIKE_TO 2048 /* 34 m; the second bike has 103 faces, the third 21 */
#define BETTER_TO 3500 /* 57 m */
#define GAP 96 /* back to the finer version this much nearer, so nothing flickers at a limit */
#define NO_LIMIT 0x7FFFFFFF /* not less: an object that is not in view has this distance */
#define NEVER (-NO_LIMIT)

/* Pairs for each version: coarser when farther than the first number, finer when nearer than the second. */
#define TABLE_WORDS 8u
static const struct {
    uint32_t at, words;
    int32_t game[TABLE_WORDS], detailed[TABLE_WORDS];
} TABLES[] = {
    /* bikes */
    {0x800B5124u, 8u, {512, NEVER, 768, 448, 960, 704, NO_LIMIT, 832},
     {FINEST_TO, NEVER, SECOND_BIKE_TO, FINEST_TO - GAP, BETTER_TO, SECOND_BIKE_TO - GAP, NO_LIMIT, BETTER_TO - GAP}},
    /* riders: the second version has fine coordinates too, so it is skipped */
    {0x800B5144u, 8u, {384, NEVER, 768, 256, 1280, 640, NO_LIMIT, 1088},
     {FINEST_TO, NEVER, FINEST_TO, FINEST_TO - GAP, BETTER_TO, FINEST_TO - GAP, NO_LIMIT, BETTER_TO - GAP}},
    /* traffic cars: the game also calculates a size from the third number, so that one stays */
    {0x800B510Cu, 6u, {1792, NEVER, 5760, 1600, NO_LIMIT, 5632}, {NO_LIMIT, NEVER, 5760, NO_LIMIT, NO_LIMIT, NO_LIMIT}},
    /* people on foot */
    {0x800B5164u, 6u, {1088, NEVER, 1472, 960, NO_LIMIT, 1344},
     {FINEST_TO, NEVER, BETTER_TO, FINEST_TO - GAP, NO_LIMIT, BETTER_TO - GAP}},
};

/* The drawing memory: a ring. The address of its first free byte is in a structure behind a pointer. */
#define DRAWING_POINTER 0x800C22A8u
#define DRAWING_FREE 0x21758u
#define RING_BYTES 103948u
#define FULL_FROM 100000u /* bytes in one picture; one that does not fit is drawn in two parts, in the wrong order */
#define ROOM_BELOW 65000u /* lower by more than the detailed versions add, so the limits do not flip to and fro */

#define PIECE_ROOM_BELOW 85000u /* room for one more detailed piece of the road; one needs about 10,000 bytes */
#define SETTLE 4                /* pictures until the size shows the last change */
#define ALL_PIECES 12           /* the longest list of pieces in view */
#define GAME_PIECES 3           /* the game: this many pieces can be detailed */

static atomic_int s_want;              /* the option; the debug server and the menu change it on another thread */
static atomic_int s_full;              /* the drawing memory is nearly full: use the limits of the game */
static atomic_int s_pieces = ALL_PIECES; /* "Detailed": this many pieces can be detailed */
static int s_shown, s_settle;          /* detailed pieces in the picture before; pictures to wait */
static uint32_t s_free_before;         /* first free byte at the picture before; 0 = unknown */
/* for the debug command: largest picture, steps back, pieces without a place for their textures, pictures with less
 * than "Detailed" gives */
static atomic_uint s_most, s_retreats, s_coarse, s_reduced;

static void measure(void) {
    const uint32_t at = psx_mod_read_word(psx_mod_read_word(DRAWING_POINTER) + DRAWING_FREE);
    const uint32_t before = s_free_before;
    s_free_before = at;
    const uint32_t used = at >= before ? at - before : at + RING_BYTES - before;
    if (used > RING_BYTES) return; /* the picture before is unknown (0) */
    if (used > s_most) s_most = used;
    if (s_want && (s_full || s_pieces < ALL_PIECES)) s_reduced++;
    if (s_settle) { s_settle--; return; }
    if (used > FULL_FROM && !s_full) {
        if (s_shown > GAME_PIECES) s_pieces = s_shown - 1;
        else s_full = 1;
        s_retreats++;
        s_settle = SETTLE;
    } else if (used < ROOM_BELOW && s_full) {
        s_full = 0;
        s_settle = SETTLE;
    } else if (used < PIECE_ROOM_BELOW && !s_full && s_pieces < ALL_PIECES) {
        s_pieces++;
        s_settle = SETTLE;
    }
}

/* ---- pieces of the road ---- */

#define PIECES 0x800D84D0u     /* 32 places of 128 bytes */
#define PIECE_LIST 0x80111460u /* the pieces in view, the nearest first: numbers of places, -1 = none */
#define PIECE_COUNT 0x800C1A30u
#define PART_FLAGS 52u        /* four bits for each part of a piece */
#define DETAILED 0x22222222u  /* the bit "detailed version" of every part */
#define TEXTURES 76u          /* the keys of up to three textures of the detailed version, -1 = none */
#define TEXTURE_PLACES 5u     /* this many of them fit into video memory */

static int far_road(void) { return s_want && !s_full; }

/* 0x80030F40: $v0 = this part of a piece is near enough */
static void road_near(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (far_road()) cpu->gpr[2] = 1;
}
/* 0x80030F48: $v0 = fewer pieces than allowed are detailed so far ($s4) */
static void road_count(struct CPUState* cpu, uint32_t a) {
    (void)a;
    cpu->gpr[2] = (int32_t)cpu->gpr[20] < (far_road() ? s_pieces : GAME_PIECES);
}
/* 0x8002ED3C: $v0 = piece $s2 of the list gets its textures into video memory. The game: only the first three */
static void road_textures(struct CPUState* cpu, uint32_t a) {
    (void)a;
    cpu->gpr[2] = far_road() || (int32_t)cpu->gpr[18] < GAME_PIECES;
}
/* 0x8002ECDC, before that: the game frees the place of a texture only when no detailed piece in view uses it. So a far
 * piece could keep a place that a nearer one needs. The places go to the nearest pieces first; a piece whose textures
 * do not all fit stays coarse. */
static void road_places(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    s_shown = 0;
    if (!far_road()) return;
    uint32_t taken[TEXTURE_PLACES], used = 0;
    uint32_t count = psx_mod_read_word(PIECE_COUNT);
    if (count > ALL_PIECES) count = ALL_PIECES;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t place = psx_mod_read_word(PIECE_LIST + i * 4u);
        if (place >= 32u) continue;
        const uint32_t piece = PIECES + place * 128u, flags = psx_mod_read_word(piece + PART_FLAGS);
        if (!(flags & DETAILED)) continue;
        uint32_t with = used;
        int fits = 1;
        for (uint32_t t = 0; t < 3u; t++) {
            const uint32_t key = psx_mod_read_word(piece + TEXTURES + t * 4u);
            uint32_t k = 0;
            if (key == 0xFFFFFFFFu) continue;
            while (k < with && taken[k] != key) k++;
            if (k < with) continue;
            if (with == TEXTURE_PLACES) { fits = 0; break; }
            taken[with++] = key;
        }
        if (fits) { used = with; s_shown++; continue; }
        psx_mod_write_word(piece + PART_FLAGS, flags & ~DETAILED);
        s_coarse++;
    }
}

/* 0x80021E08, the sky: the first thing a race picture draws. A savestate can hold the limits of the other choice, so
 * both choices write their limits. */
static void race_picture(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    measure();
    const int detailed = s_want && !s_full;
    for (size_t k = 0; k < sizeof TABLES / sizeof TABLES[0]; k++) {
        const int32_t* limits = detailed ? TABLES[k].detailed : TABLES[k].game;
        for (uint32_t i = 0; i < TABLES[k].words; i++) {
            const uint32_t at = TABLES[k].at + i * 4u, v = (uint32_t)limits[i];
            if (psx_mod_read_word(at) != v) psx_mod_write_word(at, v);
        }
    }
}

/* 0x80024910: the matrix of an object is ready at $a0, its position too. $s1 = the object, $s3 = its type. */
#define TRAFFIC_CAR 3u
static int s_far_car; /* this object is drawn with the smaller numbers; only the game's thread uses it */
static void object_matrix(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const uint32_t object = cpu->gpr[17], matrix = cpu->gpr[4];
    s_far_car = 0;
    if (!s_want || cpu->gpr[19] != TRAFFIC_CAR) return;
    if ((int32_t)psx_mod_read_word(object + 0x30u) <= FINEST_TO) return;
    const uint32_t bits = psx_mod_read_word(psx_mod_read_word(object) + 12u) >> 28; /* 4 = 16 times finer, 0 = plain */
    if (!bits) return;
    for (uint32_t i = 0; i < 9u; i++) {
        const int32_t v = (int16_t)psx_mod_read_half(matrix + i * 2u);
        psx_mod_write_half(matrix + i * 2u, (uint16_t)((v + (1 << (bits - 1u))) >> bits));
    }
    for (uint32_t i = 20u; i < 32u; i += 4u) {
        psx_mod_write_word(matrix + i, (uint32_t)((int32_t)psx_mod_read_word(matrix + i) >> bits));
    }
    s_far_car = 1;
}
/* 0x800318F0: $v0 = the same bits. The faces are sorted by their depth divided by them. */
static void object_depth(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (s_far_car) cpu->gpr[2] = 0;
}

static void forget(void) {
    s_far_car = 0;
    s_free_before = 0;
    s_full = 0;
    s_pieces = ALL_PIECES;
    s_settle = 0;
}
static void choose(void) {
    s_want = psx_mod_option_bool(!psx_mod_option_is("distant_models", "original"), "RR3D_MODELS");
}
static void activate(void) {
    forget();
    s_most = s_retreats = s_coarse = s_reduced = 0;
    choose();
}
static int option_changed(const char* option_id, const char* value) {
    (void)option_id; (void)value;
    choose();
    return 1;
}
static int command(const char* args, char* reply, int cap) {
    if (args && !strcmp(args, "on")) s_want = 1;
    if (args && !strcmp(args, "off")) s_want = 0;
    if (!reply || cap <= 0) return 0;
    const int n = snprintf(reply, (size_t)cap, "{\"detailed\":%d,\"full\":%d,\"most\":%u,\"retreats\":%u,\"coarse\":%u,"
                           "\"pieces\":%d,\"reduced\":%u}", (int)s_want, (int)s_full, (unsigned)s_most,
                           (unsigned)s_retreats, (unsigned)s_coarse, (int)s_pieces, (unsigned)s_reduced);
    return n < cap ? n : cap - 1;
}

PSX_MOD_CONSTRUCTOR(rr3d_register_models) {
    (void)psx_mod_register_command("rr3d_models", command);
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_option_changed_plugin(ID, option_changed);
    (void)psx_mod_register_savestate_plugin(ID, forget);
    (void)psx_mod_register_function_entry_plugin(ID, 0x80021E08u, race_picture);
    (void)psx_mod_register_instruction_plugin(ID, 0x80024910u, 0x8C420000u, object_matrix);
    (void)psx_mod_register_instruction_plugin(ID, 0x800318F0u, 0x24420001u, object_depth);
    (void)psx_mod_register_instruction_plugin(ID, 0x80030F40u, 0x1040000Fu, road_near);
    (void)psx_mod_register_instruction_plugin(ID, 0x80030F48u, 0x1040000Du, road_count);
    (void)psx_mod_register_function_entry_plugin(ID, 0x8002ECDCu, road_places);
    (void)psx_mod_register_instruction_plugin(ID, 0x8002ED3Cu, 0x10400017u, road_textures);
}
