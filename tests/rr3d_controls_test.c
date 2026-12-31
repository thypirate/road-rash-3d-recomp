/* A synthetic pad and race step call the registered hooks of the analog controls plugin on 2 MB of RAM. The game's side
 * is written out again here: which command bits a digital pad sets, and what the race reads. No disc data is used.
 *   clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
 *         tests/rr3d_controls_test.c src/rr3d_controls.c -o build-win/rr3d_controls_test.exe */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define MODE 0x8010F640u
#define BIKE 0x800C5F28u
#define TABLE_AT 0x800C2360u
#define TABLE 0x800BACDCu

/* PlayStation pad bits */
#define SELECT 0x0001u
#define L3 0x0002u
#define R3 0x0004u
#define RIGHT 0x0020u
#define LEFT 0x0080u
#define L2 0x0100u
#define R2 0x0200u
#define L1 0x0400u
#define R1 0x0800u
#define CIRCLE 0x2000u
#define CROSS 0x4000u
#define SQUARE 0x8000u

static uint8_t g_ram[0x200000];
static int g_checks, g_failures;
#define CHECK(ok, name)                                                                                                \
    do {                                                                                                               \
        g_checks++;                                                                                                    \
        if (!(ok)) {                                                                                                   \
            g_failures++;                                                                                              \
            printf("FAIL line %d: %s\n", __LINE__, name);                                                              \
        }                                                                                                              \
    } while (0)

/* ---- stand-ins for the framework ---- */
static int g_original, g_forced = -1, g_sets;
static PSXModPadTransform g_pad;
uint32_t psx_mod_read_word(uint32_t a) { uint32_t v; memcpy(&v, g_ram + (a & 0x1FFFFFu), 4); return v; }
uint8_t psx_mod_read_byte(uint32_t a) { return g_ram[a & 0x1FFFFFu]; }
static void put(uint32_t a, uint32_t v) { memcpy(g_ram + (a & 0x1FFFFFu), &v, 4); }
int psx_mod_option_is(const char* id, const char* v) {
    return !strcmp(id, "controls") && !strcmp(v, "original") && g_original;
}
int psx_mod_option_bool(int choice, const char* env) {
    return !strcmp(env, "RR3D_CONTROLS") && g_forced >= 0 ? g_forced : choice;
}
int psx_mod_set_pad_transform(uint32_t player, const PSXModPadTransform* t) {
    CHECK(player == 0, "only the first pad");
    g_sets++;
    memset(&g_pad, 0, sizeof g_pad);
    if (t) g_pad = *t;
    return 1;
}
static PSXModCommandFn debug;
static PSXModActivationCallback g_activate, g_loaded;
static PSXModOptionChangedCallback g_changed;
static PSXModFunctionEntryCallback g_curve, g_commands, g_steering, g_pedals;
static int g_named;
static int id_ok(const char* id) { return !strcmp(id, "rr3d.controls") && ++g_named; }
int psx_mod_register_command(const char* n, PSXModCommandFn f) {
    debug = f;
    return !strcmp(n, "rr3d_controls") && ++g_named;
}
int psx_mod_register_activation_plugin(const char* id, PSXModActivationCallback f) { g_activate = f; return id_ok(id); }
int psx_mod_register_savestate_plugin(const char* id, PSXModActivationCallback f) { g_loaded = f; return id_ok(id); }
int psx_mod_register_option_changed_plugin(const char* id, PSXModOptionChangedCallback f) {
    g_changed = f;
    return id_ok(id);
}
int psx_mod_register_function_entry_plugin(const char* id, uint32_t a, PSXModFunctionEntryCallback f) {
    if (a == 0x80056108u) g_curve = f;
    return id_ok(id);
}
int psx_mod_register_instruction_plugin(const char* id, uint32_t a, uint32_t word, PSXModFunctionEntryCallback f) {
    if (a == 0x800A095Cu && word == 0xAC82023Cu) g_commands = f; /* sw $v0, 572($a0) */
    if (a == 0x8004EFE8u && word == 0x10400003u) g_steering = f; /* beq $v0, $zero */
    if (a == 0x8005168Cu && word == 0x10400003u) g_pedals = f;   /* beq $v0, $zero */
    return id_ok(id);
}

/* ---- the pad ---- */
/* a field named in HAND() replaces its default */
#pragma GCC diagnostic ignored "-Winitializer-overrides"
typedef struct { uint32_t pressed, lx, ly, rx, ry, lt, rt, flags; } Hand;
#define PAD_HOST (PSX_MOD_PAD_HOST_GAMEPAD | PSX_MOD_PAD_HOST_LT | PSX_MOD_PAD_HOST_RT)
#define HAND(...) (Hand) { .lx = 128, .ly = 128, .rx = 128, .ry = 128, .flags = PAD_HOST, __VA_ARGS__ }

static uint32_t g_seen; /* pressed buttons as the game gets them */
static void poll_pad(Hand h) {
    PSXModPadFrame in = {.struct_size = sizeof in, .buttons = 0xFFFFu & ~h.pressed,
                         .lx = h.lx, .ly = h.ly, .rx = h.rx, .ry = h.ry,
                         .host_flags = h.flags, .host_lt = h.lt, .host_rt = h.rt};
    uint32_t stock = h.pressed; /* the framework: the stick is a D-pad too, a trigger is a button too */
    if (h.lx < 64) stock |= LEFT;
    if (h.lx > 192) stock |= RIGHT;
    if (h.lt > 100) stock |= L2;
    if (h.rt > 100) stock |= R2;
    PSXModPadOutput out = {.struct_size = sizeof out, .buttons = 0xFFFFu & ~stock,
                           .lx = 128, .ly = 128, .rx = 128, .ry = 128};
    const PSXModPadOutput before = out;
    if (g_pad.transform && !g_pad.transform(&in, &out)) out = before;
    CHECK(out.type == PSX_MOD_PAD_DIGITAL && out.struct_size == sizeof out && out.buttons <= 0xFFFFu, "a digital pad");
    g_seen = 0xFFFFu & ~out.buttons;
}

/* ---- the race step ---- */
typedef struct { int steer_analog, gas_analog; uint32_t x, y, bits, other; } Step;
static uint32_t ask(PSXModFunctionEntryCallback f, uint32_t at) {
    CPUState c;
    memset(&c, 0, sizeof c);
    f(&c, at);
    return c.gpr[2];
}
static uint32_t bend(uint32_t from, uint32_t value) {
    CPUState c;
    memset(&c, 0, sizeof c);
    c.gpr[31] = from;
    c.gpr[4] = value;
    g_curve(&c, 0x80056108u);
    return c.gpr[4];
}
#define NEW_BITS 0x5A5A5A5Au
#define OLD_BITS (~NEW_BITS) /* so every bit shows where it comes from */
static Step race_step(uint32_t old) {
    CPUState c;
    Step s;
    memset(&c, 0, sizeof c);
    put(BIKE + 572u, old);
    c.gpr[4] = BIKE;
    c.gpr[2] = NEW_BITS;
    g_commands(&c, 0x800A095Cu);
    s.bits = c.gpr[2];
    s.steer_analog = (int)ask(g_steering, 0x8004EFE8u);
    s.gas_analog = (int)ask(g_pedals, 0x8005168Cu);
    s.x = bend(0x8004F1A8u, 77u);
    s.y = bend(0x800518C8u, 99u);
    s.other = bend(0x80012345u, 55u);
    return s;
}
static uint32_t expected_bits(int steer, int pedals) {
    uint32_t v = NEW_BITS;
    const uint32_t all[] = {4u, 8u, 0x10000u, 1u, 0x200u, 0x400u, 2u, 0x8000u, 0x40000u};
    for (int i = 0; i < 9; i++)
        if (i < 3 ? steer : pedals) v = (v & ~all[i]) | (OLD_BITS & all[i]);
    return v;
}
static Step ride(Hand h, int steer, int pedals, const char* what) {
    poll_pad(h);
    const Step s = race_step(OLD_BITS);
    CHECK(s.steer_analog == steer, what);
    CHECK(s.gas_analog == pedals, what);
    CHECK(s.bits == expected_bits(steer, pedals), what);
    CHECK(s.other == 55u, "another caller of the curve");
    if (!steer) CHECK(s.x == 77u, what);
    if (!pedals) CHECK(s.y == 99u, what);
    return s;
}

static const uint32_t LAYOUTS[3][17] = {
    /* only what the plugin reads: 10 and 11 are the lean buttons, 14 and 15 change gear */
    {[10] = 8, [11] = 10}, {[10] = 0, [11] = 1}, {[10] = 8, [11] = 10, [14] = 9, [15] = 11}};
static void start(int layout, uint32_t mode) {
    memset(g_ram, 0, sizeof g_ram);
    g_ram[MODE & 0x1FFFFFu] = (uint8_t)mode;
    put(TABLE_AT, TABLE + (uint32_t)layout * 68u);
    for (int l = 0; l < 3; l++)
        for (uint32_t i = 0; i < 17; i++) put(TABLE + (uint32_t)l * 68u + i * 4u, LAYOUTS[l][i]);
    g_loaded();
}

static void stick_steers(void) {
    start(0, 1);
    (void)ride(HAND(.pressed = 0), 0, 0, "nothing used yet: the digital pad");
    (void)ride(HAND(.lx = 142), 0, 0, "inside the dead zone");
    (void)ride(HAND(.lx = 114), 0, 0, "inside the dead zone, left");
    uint32_t before = 0;
    for (uint32_t x = 143; x <= 255; x++) {
        const Step s = ride(HAND(.lx = x), 1, 0, "right");
        CHECK(s.x > 127u + 33u && s.x <= 255u, "outside the game's own dead zone");
        CHECK(s.x >= before, "more is more");
        before = s.x;
    }
    CHECK(before == 255u, "full right is full");
    CHECK(ride(HAND(.lx = 143), 1, 0, "right").x == 161u, "the turn starts softly");
    CHECK(ride(HAND(.lx = 199), 1, 0, "right").x == 208u, "half way");
    before = 255;
    for (int x = 113; x >= 0; x--) {
        const Step s = ride(HAND(.lx = (uint32_t)x), 1, 0, "left");
        CHECK(s.x < 127u - 33u, "outside the game's own dead zone");
        CHECK(s.x <= before, "more is more");
        before = s.x;
    }
    CHECK(before == 0u, "full left is full");
    CHECK(ride(HAND(.lx = 113), 1, 0, "left").x == 93u, "the turn starts softly");
    CHECK(ride(HAND(.pressed = 0), 1, 0, "let go: still analog").x == 127u, "in the middle");
    (void)ride(HAND(.pressed = LEFT), 0, 0, "D-pad left takes over");
    (void)ride(HAND(.pressed = 0), 0, 0, "D-pad let go: stays digital");
    (void)ride(HAND(.lx = 200), 1, 0, "the stick again");
    (void)ride(HAND(.pressed = RIGHT, .lx = 200), 0, 0, "D-pad right wins");
    (void)ride(HAND(.lx = 200, .ly = 0), 1, 0, "the stick again");
    (void)ride(HAND(.pressed = CIRCLE | CROSS, .lx = 200), 1, 0, "other buttons do not matter");
}
static void lean(void) {
    start(0, 1);
    (void)ride(HAND(.lx = 230), 1, 0, "stick");
    (void)ride(HAND(.pressed = L1, .lx = 230), 0, 0, "left lean button: digital");
    CHECK(g_seen == (L1 | RIGHT), "the stick is a D-pad there");
    (void)ride(HAND(.lx = 230), 1, 0, "stick");
    (void)ride(HAND(.pressed = R1), 0, 0, "right lean button: digital");
    start(1, 1); /* no lean buttons in this layout */
    (void)ride(HAND(.pressed = L1 | R1, .lx = 230), 1, 0, "L1 and R1 are attacks");
    put(TABLE + 68u + 40u, 8u); /* one lean button alone does not exist */
    (void)ride(HAND(.pressed = L1 | R1, .lx = 230), 1, 0, "both are needed");
    put(TABLE + 68u + 40u, 3u);
    put(TABLE + 68u + 44u, 4u);
    (void)ride(HAND(.pressed = L1 | R1, .lx = 230), 1, 0, "3 is a D-pad button");
    put(TABLE + 68u + 40u, 4u);
    (void)ride(HAND(.pressed = L1 | R1, .lx = 230), 0, 0, "4 is a button");
}
static void pedals(void) {
    start(0, 1);
    (void)ride(HAND(.rt = 20, .lt = 20), 0, 0, "triggers not really pulled");
    uint32_t before = 127;
    for (uint32_t t = 21; t <= 255; t++) {
        const Step s = ride(HAND(.rt = t), 0, 1, "throttle");
        CHECK(s.y < 127u - 33u && s.y <= before, "throttle grows");
        before = s.y;
    }
    CHECK(before == 0u && ride(HAND(.rt = 240), 0, 1, "throttle").y == 0u, "full a little before the end");
    CHECK(ride(HAND(.rt = 235), 0, 1, "throttle").y > 0u, "but not much");
    before = 127;
    for (uint32_t t = 21; t <= 255; t++) {
        const Step s = ride(HAND(.lt = t), 0, 1, "brake");
        CHECK(s.y > 127u + 33u && s.y >= before && s.y <= 255u, "brake grows");
        before = s.y;
    }
    CHECK(before == 255u, "full brake");
    CHECK(ride(HAND(.rt = 21), 0, 1, "throttle").y == 93u, "starts softly");
    CHECK(ride(HAND(.lt = 21), 0, 1, "brake").y == 161u, "starts softly");
    CHECK(ride(HAND(.rt = 255, .lt = 60), 0, 1, "both").y > 160u, "the brake wins");
    CHECK(ride(HAND(.ry = 0), 0, 1, "right stick up").y == 0u, "throttle");
    CHECK(ride(HAND(.ry = 255), 0, 1, "right stick down").y == 255u, "brake");
    CHECK(ride(HAND(.ry = 60, .rt = 255), 0, 1, "stick and trigger").y == 0u, "the stronger throttle");
    CHECK(ride(HAND(.ry = 0, .rt = 40), 0, 1, "stick and trigger").y == 0u, "the stronger throttle");
    CHECK(ride(HAND(.ry = 255, .rt = 255), 0, 1, "stick down, throttle").y == 255u, "the brake wins");
    CHECK(ride(HAND(.ry = 255, .lt = 40), 0, 1, "stick down, brake").y == 255u, "the stronger brake");
    CHECK(ride(HAND(.ry = 0, .lt = 255), 0, 1, "stick up, brake").y == 255u, "the brake wins");
    CHECK(ride(HAND(.pressed = 0), 0, 1, "let go: still analog").y == 127u, "no throttle");
    (void)ride(HAND(.pressed = CROSS), 0, 0, "Cross takes over");
    (void)ride(HAND(.pressed = 0), 0, 0, "stays digital");
    (void)ride(HAND(.rt = 200), 0, 1, "trigger");
    (void)ride(HAND(.pressed = SQUARE, .rt = 200), 0, 0, "Square takes over");
    (void)ride(HAND(.lx = 0, .rt = 200), 1, 1, "stick and trigger");
    (void)ride(HAND(.pressed = CROSS, .lx = 0), 1, 0, "stick and Cross");
    (void)ride(HAND(.pressed = LEFT, .rt = 200), 0, 1, "D-pad and trigger");
}
static void buttons(void) {
    start(0, 1);
    poll_pad(HAND(.lt = 255, .rt = 255));
    CHECK(g_seen == 0, "pedals are not L2 and R2");
    poll_pad(HAND(.pressed = L3));
    CHECK((g_seen & ~L3) == L2, "left click is L2");
    poll_pad(HAND(.pressed = R3 | CIRCLE));
    CHECK((g_seen & ~R3) == (R2 | CIRCLE), "right click is R2");
    poll_pad(HAND(.pressed = L2 | R2));
    CHECK(g_seen == (L2 | R2), "other buttons set to L2 and R2 stay");
    poll_pad(HAND(.pressed = L2 | R2, .lt = 20, .rt = 20));
    CHECK(g_seen == (L2 | R2), "a trigger at rest is not pulled");
    poll_pad(HAND(.pressed = L2 | R2, .lt = 21, .rt = 21));
    CHECK(g_seen == 0, "but the button of a pulled trigger goes");
    poll_pad(HAND(.pressed = L2 | R2, .flags = PSX_MOD_PAD_HOST_GAMEPAD));
    CHECK(g_seen == (L2 | R2), "a gamepad without analog triggers keeps its buttons");
    (void)ride(HAND(.rt = 255, .lt = 255, .flags = PSX_MOD_PAD_HOST_GAMEPAD), 0, 0, "and has no pedals");
    const uint32_t right_only = PSX_MOD_PAD_HOST_GAMEPAD | PSX_MOD_PAD_HOST_RT;
    (void)ride(HAND(.rt = 255, .lt = 255, .flags = right_only), 0, 1, "one trigger");
    CHECK(g_seen == L2, "the other one is a button");
    start(1, 1);
    poll_pad(HAND(.rt = 255, .pressed = L3));
    CHECK((g_seen & ~L3) == L2, "second layout: the same");
    start(2, 1);
    CHECK(ride(HAND(.rt = 255, .lt = 255, .ry = 0), 0, 1, "manual gears: right stick").y == 0u, "throttle");
    CHECK(g_seen == (L2 | R2), "the triggers change gear");
    start(2, 1);
    (void)ride(HAND(.rt = 255, .lt = 255), 0, 0, "manual gears: no pedals");
    start(0, 0); /* menus */
    poll_pad(HAND(.rt = 255, .lt = 255, .lx = 0, .pressed = CROSS | L3));
    CHECK(g_seen == (L2 | R2 | LEFT | CROSS | L3), "menus get the pad as it is");
    start(0, 1);
    (void)ride(HAND(.lx = 0, .ry = 0, .rt = 255, .flags = 0), 0, 0, "a keyboard is a digital pad");
    CHECK(g_seen == (LEFT | R2), "with all its buttons");
    (void)ride(HAND(.lx = 0, .rt = 200), 1, 1, "gamepad");
    (void)ride(HAND(.pressed = LEFT | CROSS, .flags = 0), 0, 0, "keyboard after a gamepad");
}
/* How long the game sees Select in the next pad reads, all with the same buttons held. */
static int select_reads(Hand h, int reads) {
    int n = 0;
    for (int i = 0; i < reads; i++) {
        poll_pad(h);
        n += (g_seen & SELECT) != 0;
    }
    return n;
}
static void wait_ms(int ms) {
    struct timespec a, b;
    (void)timespec_get(&a, TIME_UTC);
    do (void)timespec_get(&b, TIME_UTC);
    while ((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000 < ms);
}
static void view_button(void) {
    static const uint32_t SHORTCUT[] = {L3, R3, L1, R1};
    for (int layout = 0; layout < 3; layout++) {
        start(layout, 1);
        (void)select_reads(HAND(.pressed = 0), 2);
        for (int again = 0; again < 2; again++) {
            CHECK(select_reads(HAND(.pressed = SELECT), 9) == 0, "Select waits while it is down");
            poll_pad(HAND(.pressed = CIRCLE));
            CHECK(g_seen == (SELECT | CIRCLE), "and comes when it is let go");
            CHECK(select_reads(HAND(.pressed = 0), 20) == 5, "for six reads, once");
        }
        for (int i = 0; i < 4; i++) {
            (void)select_reads(HAND(.pressed = SELECT), 3);
            CHECK(select_reads(HAND(.pressed = SELECT | SHORTCUT[i]), 3) == 0, "a shortcut");
            CHECK(select_reads(HAND(.pressed = SELECT), 3) == 0, "its button let go first");
            CHECK(select_reads(HAND(.pressed = 0), 9) == 0, "is no Select");
            (void)select_reads(HAND(.pressed = SHORTCUT[i]), 3);
            CHECK(select_reads(HAND(.pressed = SELECT | SHORTCUT[i]), 3) == 0, "the other button first");
            CHECK(select_reads(HAND(.pressed = 0), 9) == 0, "is no Select either");
        }
        (void)select_reads(HAND(.pressed = SELECT), 3);
        (void)select_reads(HAND(.pressed = SELECT, .lt = 255, .rt = 255), 3);
        CHECK(select_reads(HAND(.pressed = 0), 9) == 6, "riding on is no shortcut");
        (void)select_reads(HAND(.pressed = SELECT), 3);
        wait_ms(170); /* the menu was open */
        CHECK(select_reads(HAND(.pressed = 0), 9) == 0, "nothing after the menu");
        (void)select_reads(HAND(.pressed = SELECT), 3);
        wait_ms(60);
        CHECK(select_reads(HAND(.pressed = 0), 9) == 6, "a slow picture is no menu");
        (void)select_reads(HAND(.pressed = SELECT), 3);
        g_loaded();
        CHECK(select_reads(HAND(.pressed = 0), 9) == 0, "nothing after a load");
        (void)select_reads(HAND(.pressed = SELECT), 3);
        poll_pad(HAND(.pressed = 0));
        g_loaded();
        CHECK(select_reads(HAND(.pressed = 0), 9) == 0, "a load ends it");
    }
    (void)select_reads(HAND(.pressed = SELECT), 3);
    g_ram[MODE & 0x1FFFFFu] = 3; /* paused */
    CHECK(select_reads(HAND(.pressed = SELECT), 3) == 3, "the pause menu gets Select as it is");
    g_ram[MODE & 0x1FFFFFu] = 1;
    CHECK(select_reads(HAND(.pressed = 0), 9) == 0, "and nothing is left of it");
    CHECK(select_reads(HAND(.pressed = SELECT, .flags = 0), 3) == 3, "a keyboard too");
}
static void options(void) {
    char text[200];
    start(0, 1);
    (void)ride(HAND(.lx = 0, .rt = 200), 1, 1, "modern");
    CHECK(debug("", text, sizeof text) > 0, "the debug command");
    CHECK(strstr(text, "\"modern\":1,\"steer\":1,\"pedals\":1,\"x\":-127"), "the debug command");
    CHECK(debug("", text, 8) == 7 && debug("", NULL, 0) == 0, "a short answer");
    g_loaded();
    const Step s = race_step(OLD_BITS);
    CHECK(s.steer_analog == 1, "a savestate: the held stick counts at once");
    poll_pad(HAND(.pressed = 0));
    g_loaded();
    (void)ride(HAND(.pressed = 0), 0, 0, "a savestate: digital until the stick moves");
    (void)ride(HAND(.lx = 0, .rt = 200), 1, 1, "modern");
    g_original = 1;
    g_sets = 0;
    CHECK(g_changed("controls", "original") == 1 && g_sets == 1 && !g_pad.transform, "the pad is given back");
    (void)ride(HAND(.lx = 0, .rt = 200), 0, 0, "original");
    CHECK(g_seen == (LEFT | R2), "original pad");
    CHECK(g_changed("controls", "original") == 1 && g_sets == 1, "nothing to change");
    g_original = 0;
    CHECK(g_changed("controls", "modern") == 1 && g_sets == 2 && g_pad.transform, "modern again");
    (void)ride(HAND(.pressed = 0), 0, 0, "starts digital");
    g_activate();
    CHECK(g_sets == 3 && g_pad.transform, "a new session sets it again");
    g_forced = 0;
    g_activate();
    CHECK(debug("", text, sizeof text) > 0 && strstr(text, "\"modern\":0"), "the test switch");
    g_forced = -1;
}

int main(void) {
    CHECK(g_named == 8 && debug && g_activate && g_loaded && g_changed, "registered");
    CHECK(g_curve && g_commands && g_steering && g_pedals, "hooks at the right instructions");
    if (g_failures) return 1;
    g_activate();
    CHECK(g_pad.transform && g_pad.struct_size == sizeof g_pad && g_pad.initial_type == PSX_MOD_PAD_DIGITAL
              && g_pad.allowed_types == PSX_MOD_PAD_TYPE_BIT(PSX_MOD_PAD_DIGITAL), "a digital pad is presented");
    stick_steers();
    lean();
    pedals();
    buttons();
    view_button();
    options();
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures != 0;
}
