/* Road Rash 3D: Analog Controls (rr3d.enhancement.controls).
 *
 * The game can be played with an analog pad: the left stick steers gradually, the right stick is throttle and brake.
 * But with such a pad it ignores the D-pad and the throttle and brake buttons, and it moves the other buttons around.
 * So a gamepad normally arrives as a digital pad, and its stick steers fully or not at all.
 *
 * "Modern" keeps the digital pad and its buttons, and lets the game use its analog code for one thing at a time:
 *   - steering: the left stick. The D-pad, or a lean button, takes it back to the digital code;
 *   - throttle and brake: right and left trigger, or the right stick. Cross and Square take it back.
 * The last one used stays in charge, so that letting go of a stick is still an analog movement.
 *
 * The game has one flag for "analog pad". The hooks answer it for the player's bike where the race reads it, and give
 * the curve routine the stick. The pad routine works out the commands of a digital pad; the bits of the part that is
 * analog now are put back there, because with an analog pad the game leaves them alone.
 *
 * The triggers also send L2 and R2. In a race those two buttons move to a click of the left and the right stick. In the
 * layout with manual gears the triggers stay buttons: they change gear.
 * Select changes the view as soon as it goes down. But Select + L3 opens the menu of this port, and with R1, L1 and R3
 * it is a shortcut as well. So in a race the game gets Select when it is let go, and not at all after a shortcut.
 * A keyboard stays a digital pad. "Original" changes nothing. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "rr3d.controls"

#define MODE 0x8010F640u   /* byte: 1 = a race runs, 3 = its pause menu */
#define COMMANDS 572u      /* in a bike: what the rider does, one bit each */
#define LAYOUT_TABLE 0x800C2360u /* address of the button layout: one word for each command, the number of a button */
#define LEAN_LEFT 40u /* in the table */
#define LEAN_RIGHT 44u
#define GEAR_DOWN 56u
#define FIRST_REAL_BUTTON 4u /* 0 to 3 are the D-pad: the layout has no button for it */

/* command bits that the pad routine sets for a digital pad */
#define PEDAL_BITS 0x00048603u /* throttle 1, 0x200, 0x400; brake 2, 0x8000, 0x40000 */
#define STEER_BITS 0x0001000Cu /* left 4, right 8, let go 0x10000 */

/* where the curve routine is called from */
#define FROM_STEERING 0x8004F1A8u
#define FROM_PEDALS 0x800518C8u

/* PlayStation pad bits, 0 = pressed */
#define PAD_SELECT 0x0001u
#define PAD_L3 0x0002u
#define PAD_R3 0x0004u
#define PAD_RIGHT 0x0020u
#define PAD_LEFT 0x0080u
#define PAD_L2 0x0100u
#define PAD_R2 0x0200u
#define PAD_L1 0x0400u
#define PAD_R1 0x0800u
#define PAD_CROSS 0x4000u
#define PAD_SQUARE 0x8000u

/* The curve of the game starts 33 from the middle, a quarter of the way. The stick starts earlier and is spread over
 * the rest; full is full. */
#define MIDDLE 127
#define GAME_DEAD 33
#define FULL 127
#define STICK_DEAD 14
#define TRIGGER_DEAD 20

#define TAP 6            /* pad reads that Select then stays down: a slow race step still sees it */
#define MENU_WAS_OPEN 150 /* milliseconds between two pad reads: the menu opens before the pad is read again */

static int s_modern;
static int s_steer, s_pedals;        /* this part is analog now */
static int s_x, s_gas;               /* -127 to 127: right, throttle */
static int s_select, s_shortcut, s_tap; /* Select is down, a shortcut came with it, pad reads left */
static uint32_t s_pad = 0xFFFFu;     /* the real buttons, without the stick */

static int spread(int v, int dead, int most) { /* 0 to most: 0, or 34 to 127 */
    if (v <= dead) return 0;
    if (v > most) v = most;
    return GAME_DEAD + ((v - dead) * (FULL - GAME_DEAD) + (most - dead) - 1) / (most - dead);
}
static int stick(uint32_t v) {
    const int d = (int)v - 128;
    return d < 0 ? -spread(-d, STICK_DEAD, FULL) : spread(d, STICK_DEAD, FULL);
}

static int has_button(uint32_t which) {
    return psx_mod_read_word(psx_mod_read_word(LAYOUT_TABLE) + which) >= FIRST_REAL_BUTTON;
}
static int64_t now(void) {
    struct timespec t;
    return timespec_get(&t, TIME_UTC) ? (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000 : 0;
}
static uint32_t late_select(uint32_t b) {
    static int64_t last;
    const int64_t at = now(), gap = at - last;
    const int down = !(b & PAD_SELECT);
    last = at;
    if (down && !s_select) s_shortcut = 0;
    if ((~b & (PAD_L3 | PAD_R3 | PAD_L1 | PAD_R1)) || gap > MENU_WAS_OPEN) s_shortcut = 1;
    if (!down && s_select && !s_shortcut) s_tap = TAP;
    s_select = down;
    if (!s_tap) return b | PAD_SELECT;
    s_tap--;
    return b & ~PAD_SELECT;
}
static int transform(const PSXModPadFrame* in, PSXModPadOutput* out) {
    const int gamepad = (in->host_flags & PSX_MOD_PAD_HOST_GAMEPAD) != 0;
    s_x = s_gas = 0;
    s_pad = in->buttons & 0xFFFFu;
    if (!gamepad) return 0;
    s_x = stick(in->lx);
    s_gas = -stick(in->ry);
    if (psx_mod_read_byte(MODE) != 1u) {
        s_select = s_tap = 0;
        return 0;
    }
    /* the real buttons decide: a trigger is no shortcut */
    uint32_t b = (out->buttons & 0xFFFFu & ~PAD_SELECT) | (late_select(s_pad) & PAD_SELECT);
    if (has_button(GEAR_DOWN)) {
        out->buttons = b;
        return 1;
    }
    if (in->host_flags & PSX_MOD_PAD_HOST_RT) {
        const int gas = spread((int)in->host_rt, TRIGGER_DEAD, 240);
        if (gas > s_gas && s_gas >= 0) s_gas = gas;
        if ((int)in->host_rt > TRIGGER_DEAD) b |= PAD_R2; /* the trigger, not a button that someone set to R2 */
        if (!(in->buttons & PAD_R3)) b &= ~PAD_R2;
    }
    if (in->host_flags & PSX_MOD_PAD_HOST_LT) { /* the brake wins */
        const int brake = spread((int)in->host_lt, TRIGGER_DEAD, 240);
        if (brake && -brake < s_gas) s_gas = -brake;
        if ((int)in->host_lt > TRIGGER_DEAD) b |= PAD_L2;
        if (!(in->buttons & PAD_L3)) b &= ~PAD_L2;
    }
    out->buttons = b;
    return 1;
}

static int lean_button(void) {
    return has_button(LEAN_LEFT) && has_button(LEAN_RIGHT) && (~s_pad & (PAD_L1 | PAD_R1));
}
/* The pad routine is about to store the commands of the player's bike ($v0, at $a0 + 572). */
static void commands(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (!s_modern) return;
    if (~s_pad & (PAD_LEFT | PAD_RIGHT) || lean_button()) s_steer = 0;
    else if (s_x) s_steer = 1;
    if (~s_pad & (PAD_CROSS | PAD_SQUARE)) s_pedals = 0;
    else if (s_gas) s_pedals = 1;
    const uint32_t keep = (s_steer ? STEER_BITS : 0u) | (s_pedals ? PEDAL_BITS : 0u);
    if (keep) cpu->gpr[2] = (cpu->gpr[2] & ~keep) | (psx_mod_read_word(cpu->gpr[4] + COMMANDS) & keep);
}
/* "Is the pad analog?" Asked only for the player's bike. The game asks a third time for nitro. The answer there stays
 * no: an analog pad has a button for nitro, a digital one two quick pulls of the throttle with D-pad down. The analog
 * code counts full pulls of the trigger as well, so that works the same way, and a kick (D-pad down too) wastes no
 * nitro. */
static void steering_asks(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (s_modern && s_steer) cpu->gpr[2] = 1;
}
static void pedals_ask(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (s_modern && s_pedals) cpu->gpr[2] = 1;
}
static uint32_t axis(int v) { /* 0 to 255, both ends are full */
    return v >= FULL ? 255u : (uint32_t)(MIDDLE + v);
}
/* $a0 is a stick: right is more, up (throttle) is less. */
static void curve(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (!s_modern) return;
    if (s_steer && cpu->gpr[31] == FROM_STEERING) cpu->gpr[4] = axis(s_x);
    if (s_pedals && cpu->gpr[31] == FROM_PEDALS) cpu->gpr[4] = axis(-s_gas);
}

static void forget(void) { s_steer = s_pedals = s_select = s_tap = 0; }
static void choose(void) {
    static const PSXModPadTransform T = {sizeof T, PSX_MOD_PAD_TYPE_BIT(PSX_MOD_PAD_DIGITAL), PSX_MOD_PAD_DIGITAL,
                                         transform};
    const int modern = psx_mod_option_bool(!psx_mod_option_is("controls", "original"), "RR3D_CONTROLS");
    if (modern == s_modern) return;
    s_modern = modern;
    s_x = s_gas = 0;
    s_pad = 0xFFFFu;
    forget();
    (void)psx_mod_set_pad_transform(0, modern ? &T : NULL);
}
static void activate(void) {
    s_modern = 0; /* a new session has no transform yet */
    choose();
}
static int option_changed(const char* option_id, const char* value) {
    (void)option_id; (void)value;
    choose();
    return 1;
}
static int command(const char* args, char* reply, int cap) { /* test aid */
    (void)args;
    if (!reply || cap <= 0) return 0;
    const int n = snprintf(reply, (size_t)cap,
                           "{\"modern\":%d,\"steer\":%d,\"pedals\":%d,\"x\":%d,\"gas\":%d"
                           ",\"pad\":%u}",
                           s_modern, s_steer, s_pedals, s_x, s_gas, (unsigned)s_pad);
    return n < cap ? n : cap - 1;
}

PSX_MOD_CONSTRUCTOR(rr3d_register_controls) {
    (void)psx_mod_register_command("rr3d_controls", command);
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_option_changed_plugin(ID, option_changed);
    (void)psx_mod_register_savestate_plugin(ID, forget);
    (void)psx_mod_register_function_entry_plugin(ID, 0x80056108u, curve);
    (void)psx_mod_register_instruction_plugin(ID, 0x800A095Cu, 0xAC82023Cu, commands);
    (void)psx_mod_register_instruction_plugin(ID, 0x8004EFE8u, 0x10400003u, steering_asks);
    (void)psx_mod_register_instruction_plugin(ID, 0x8005168Cu, 0x10400003u, pedals_ask);
}
