/* Road Rash 3D: Quick Attack (rr3d.enhancement.quick-attack).
 *
 * A punch or kick of the game takes about 0.6 to 0.7 seconds, and the rider can do nothing else until it is over.
 * "Quick" plays the attacks of the player's rider 1.5 times as fast. Rivals keep their speed.
 *
 * Every pose of a clip stays for a number of ticks of the race clock (300 a second). The game sets it in the record of
 * the animation when a clip starts. Who is hit is decided when the swing starts, so a hit does as much damage as before.
 * But the next attack has to wait for the last pose, and so has the riding pose.
 * So the plugin only shortens that number. Two thirds of it is often no whole number: then the poses take turns, 6, 7
 * and 7 for 10. It knows an attack by the number of the animation: 50 to 87 in the game's own code.
 * "Original" changes nothing. */
#include <stdint.h>
#include <stdio.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "rr3d.quick-attack"

#define PLAYER 0x800C1D70u  /* address of the player's bike */
#define B_RIDER 876u        /* in a bike: its rider */
#define O_ANIMATION 524u    /* in a rider: number of the animation, half a word */
#define O_RECORD 526u       /* number of the animation record, one byte; 255 = none */
#define FIRST_ATTACK 50u
#define ATTACKS 38u

#define RECORDS 0x800D9658u
#define RECORD_SIZE 2392u
#define RECORD_COUNT 23u
#define R_OBJECT 0u
#define R_EVENTS 4u         /* 12 bytes each: clip, kind, flags, ticks */
#define R_EVENT 12u
#define R_POSE 16u
#define R_POSE_TICKS 24u
#define R_CLIP 40u
#define CLIP_TICKS 18u
#define KIND_BLEND 4u       /* from one clip to the next: not part of the attack */
#define OWN_TICKS 8u        /* flag: the event names the ticks, not the clip */
#define USUAL_TICKS 10u     /* where both say 0 */

static int s_quick;
static uint32_t s_shortened; /* clips, for tests */

static uint32_t rd(uint32_t a) { return psx_mod_read_word(a); }
static int in_ram(uint32_t a) { return a >= 0x80010000u && a < 0x80200000u && !(a & 3u); }

/* What the game sets when the clip of this record starts; 0 = leave it alone. */
static uint32_t game_ticks(uint32_t record) {
    const uint32_t events = rd(record + R_EVENTS), clip = rd(record + R_CLIP), number = rd(record + R_EVENT);
    if (!in_ram(events) || !in_ram(clip) || number > 255u) return 0;
    const uint32_t event = events + number * 12u;
    if (psx_mod_read_byte(event + 1u) == KIND_BLEND) return 0;
    const uint32_t ticks =
        psx_mod_read_byte(event + 2u) & OWN_TICKS ? psx_mod_read_byte(event + 3u) : psx_mod_read_half(clip + CLIP_TICKS);
    return ticks ? ticks : USUAL_TICKS;
}
/* 0x80091B98: the animations are about to move on. */
static void animations(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    if (!s_quick) return;
    const uint32_t bike = rd(PLAYER);
    if (!in_ram(bike)) return;
    const uint32_t rider = rd(bike + B_RIDER);
    if (!in_ram(rider) || psx_mod_read_half(rider + O_ANIMATION) - FIRST_ATTACK >= ATTACKS) return;
    const uint32_t number = psx_mod_read_byte(rider + O_RECORD);
    if (number >= RECORD_COUNT) return;
    const uint32_t record = RECORDS + number * RECORD_SIZE;
    if (rd(record + R_OBJECT) != rider) return;
    const uint32_t ticks = game_ticks(record), has = rd(record + R_POSE_TICKS), pose = rd(record + R_POSE);
    const uint32_t less = ticks * 2u / 3u;
    /* Neither the game's number nor one from here: the game wants something special. */
    if (!less || pose > 0xFFFFu || (has != ticks && has != less && has != less + 1u)) return;
    psx_mod_write_word(record + R_POSE_TICKS, (pose + 1u) * ticks * 2u / 3u - pose * ticks * 2u / 3u);
    s_shortened += has == ticks;
}

static void choose(void) {
    s_quick = psx_mod_option_bool(!psx_mod_option_is("attack_speed", "original"), "RR3D_QUICK_ATTACK");
}
static int option_changed(const char* option_id, const char* value) {
    (void)option_id; (void)value;
    choose();
    return 1;
}
static int command(const char* args, char* reply, int cap) { /* test aid */
    (void)args;
    if (!reply || cap <= 0) return 0;
    const int n = snprintf(reply, (size_t)cap, "{\"quick\":%d,\"shortened\":%u}", s_quick, (unsigned)s_shortened);
    return n < cap ? n : cap - 1;
}

PSX_MOD_CONSTRUCTOR(rr3d_register_attack) {
    (void)psx_mod_register_command("rr3d_attack", command);
    (void)psx_mod_register_activation_plugin(ID, choose);
    (void)psx_mod_register_option_changed_plugin(ID, option_changed);
    (void)psx_mod_register_function_entry_plugin(ID, 0x80091B98u, animations);
}
