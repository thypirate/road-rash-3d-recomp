/* Road Rash 3D: steady geometry (rr3d.enhancement.geometry).
 *
 * The console rounds every projected corner to a whole pixel and stretches textures without regard to depth. Road lines
 * then zigzag and jump from picture to picture, and the grain of the road bends. The framework's PGXP knows the exact
 * place and depth of a corner. This plugin is its switch (game.toml: pgxp_mod_only). The texture levels in game.toml,
 * against shimmer far away, only work on corners that PGXP follows.
 *
 * PGXP can follow every load and store by itself, but in a race that costs half as much time again. So in a race it
 * rests, and SITES names the few places where the game copies corners: from the GTE into a table, from a table into a
 * drawing packet, and from a table back into the GTE for the area test. The hooks only tell PGXP; the game's own
 * memory and registers stay as they are. Menus draw little, so there PGXP follows everything. */
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "pgxp.h"
#include "rr3d_geometry.h"

#define ID "rr3d.geometry"
#define MODE 0x8010F640u    /* byte: 1 = a race runs */
#define WARM_UP 0x8010F643u /* byte: not 0 while a race loads */
#define SXY0 12u            /* the GTE's three projected corners: data registers 12 to 14 */

extern void gte_geometry_correction_set(int enabled);
extern void gpu_texture_correction_set(int enabled);

/* What a site does. 1 to 4 = copy that many corners. TABLE + n = store GTE register n.
 * AREA and FACE load the corners of a face for the area test, TEST runs it. FACE_QUAD and FACE_TRIANGLE draw a FACE. */
enum { AREA = 5, FACE = 6, FACE_QUAD = 7, FACE_TRIANGLE = 8, TEST = 9, TABLE = 16 };

typedef struct { uint8_t from; int16_t from_offset; uint8_t to; int16_t to_offset; } Corner; /* registers + offsets */
typedef struct { uint32_t address, instruction; uint8_t kind; Corner corners[4]; } Site;

/* In order of address. Every hook runs before its instruction, where all named registers are still valid. */
static const Site SITES[] = {
    {0x80010170u, 0xAC88FFFCu, TABLE + 14, {{4, -4, 0, 0}}},
    {0x80010234u, 0xE88E0000u, TABLE + 14, {{4, 0, 0, 0}}},
    {0x800102C4u, 0xE88E0000u, TABLE + 14, {{4, 0, 0, 0}}},
    {0x80010344u, 0xE8EE0000u, TABLE + 14, {{7, 0, 0, 0}}},
    {0x8002012Cu, 0x8C420000u, 1, {{2, 0, 16, -28}}},
    {0x80020160u, 0x8E220000u, 1, {{17, 0, 16, -20}}},
    {0x80020178u, 0x8C820000u, 1, {{4, 0, 16, -12}}},
    {0x80020190u, 0x8CC20000u, 1, {{6, 0, 16, -4}}},
    {0x80021C94u, 0x8E220000u, 1, {{17, 0, 7, -28}}},
    {0x80021CA4u, 0x8D020000u, 1, {{8, 0, 7, -20}}},
    {0x80021CB4u, 0x8E230000u, 1, {{17, 0, 7, -12}}},
    {0x80021CC4u, 0x8D020000u, 1, {{8, 0, 7, -4}}},
    {0x80028188u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x80028410u, 0x8E420018u, 3, {{16, 24, 5, 8}, {17, 24, 5, 20}, {18, 24, 5, 32}}},
    {0x80028674u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x80028970u, 0x8E620018u, 4, {{16, 24, 5, 8}, {17, 24, 5, 20}, {18, 24, 5, 32}, {19, 24, 5, 44}}},
    {0x80028BD0u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x80028ECCu, 0x8E620018u, 4, {{16, 24, 5, 8}, {17, 24, 5, 20}, {18, 24, 5, 32}, {19, 24, 5, 44}}},
    {0x80029040u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x8002925Cu, 0x8EC40018u, 4, {{17, 24, 3, 8}, {16, 24, 3, 12}, {19, 24, 3, 16}, {22, 24, 3, 20}}},
    {0x80029424u, 0x8C840000u, AREA, {{4, 0, 0, 0}, {3, 0, 0, 0}, {2, 0, 0, 0}}},
    {0x80029444u, 0x4B400006u, TEST, {{0}}},
    {0x8002960Cu, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x800297BCu, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x8002980Cu, 0x8C420000u, 1, {{2, 0, 4, 20}}},
    {0x8002985Cu, 0x8C420000u, 1, {{2, 0, 4, 32}}},
    {0x800299B4u, 0x8C840000u, AREA, {{4, 0, 0, 0}, {3, 0, 0, 0}, {2, 0, 0, 0}}},
    {0x800299D4u, 0x4B400006u, TEST, {{0}}},
    {0x80029BC4u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x80029D84u, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x80029DD4u, 0x8C420000u, 1, {{2, 0, 4, 20}}},
    {0x80029E24u, 0x8C420000u, 1, {{2, 0, 4, 32}}},
    {0x80029E78u, 0x8C430000u, 1, {{2, 0, 4, 44}}},
    {0x8002A06Cu, 0x8C840000u, AREA, {{4, 0, 0, 0}, {3, 0, 0, 0}, {2, 0, 0, 0}}},
    {0x8002A08Cu, 0x4B400006u, TEST, {{0}}},
    {0x8002A258u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x8002A408u, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x8002A458u, 0x8C420000u, 1, {{2, 0, 4, 20}}},
    {0x8002A4A8u, 0x8C420000u, 1, {{2, 0, 4, 32}}},
    {0x8002A600u, 0x8C840000u, AREA, {{4, 0, 0, 0}, {3, 0, 0, 0}, {2, 0, 0, 0}}},
    {0x8002A620u, 0x4B400006u, TEST, {{0}}},
    {0x8002A814u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x8002A9D4u, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x8002AA24u, 0x8C420000u, 1, {{2, 0, 4, 20}}},
    {0x8002AA74u, 0x8C420000u, 1, {{2, 0, 4, 32}}},
    {0x8002AAC8u, 0x8C430000u, 1, {{2, 0, 4, 44}}},
    {0x8002AC50u, 0x8C840000u, AREA, {{4, 0, 0, 0}, {3, 0, 0, 0}, {2, 0, 0, 0}}},
    {0x8002AC70u, 0x4B400006u, TEST, {{0}}},
    {0x8002AE14u, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x8002AE64u, 0x8C420000u, 1, {{2, 0, 4, 20}}},
    {0x8002AEB4u, 0x8C420000u, 1, {{2, 0, 4, 32}}},
    {0x8002AF7Cu, 0x8C840000u, AREA, {{4, 0, 0, 0}, {3, 0, 0, 0}, {2, 0, 0, 0}}},
    {0x8002AF9Cu, 0x4B400006u, TEST, {{0}}},
    {0x8002B174u, 0x8C420000u, 1, {{2, 0, 7, 8}}},
    {0x8002B1C4u, 0x8C420000u, 1, {{2, 0, 7, 20}}},
    {0x8002B214u, 0x8C420000u, 1, {{2, 0, 7, 32}}},
    {0x8002B284u, 0x8C420000u, 1, {{2, 0, 7, 44}}},
    {0x8002B4B8u, 0x8C840000u, AREA, {{4, 0, 0, 0}, {3, 0, 0, 0}, {2, 0, 0, 0}}},
    {0x8002B4D8u, 0x4B400006u, TEST, {{0}}},
    {0x8002B610u, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x8002B62Cu, 0x8C420000u, 1, {{2, 0, 4, 16}}},
    {0x8002B648u, 0x8C460000u, 1, {{2, 0, 4, 24}}},
    {0x8002B7C8u, 0x8C840000u, AREA, {{4, 0, 0, 0}, {3, 0, 0, 0}, {2, 0, 0, 0}}},
    {0x8002B7E8u, 0x4B400006u, TEST, {{0}}},
    {0x8002B950u, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x8002B96Cu, 0x8C420000u, 1, {{2, 0, 4, 16}}},
    {0x8002B98Cu, 0x8C420000u, 1, {{2, 0, 4, 24}}},
    {0x8002B9A8u, 0x8C450000u, 1, {{2, 0, 4, 32}}},
    {0x8002BB50u, 0x8C840000u, AREA, {{4, 0, 0, 0}, {3, 0, 0, 0}, {2, 0, 0, 0}}},
    {0x8002BB70u, 0x4B400006u, TEST, {{0}}},
    {0x8002BCA8u, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x8002BCC4u, 0x8C420000u, 1, {{2, 0, 4, 16}}},
    {0x8002BCE0u, 0x8C460000u, 1, {{2, 0, 4, 24}}},
    {0x8002BDF0u, 0x8C840000u, AREA, {{4, 0, 0, 0}, {3, 0, 0, 0}, {2, 0, 0, 0}}},
    {0x8002BE10u, 0x4B400006u, TEST, {{0}}},
    {0x8002BF80u, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x8002BF9Cu, 0x8C420000u, 1, {{2, 0, 4, 16}}},
    {0x8002BFBCu, 0x8C420000u, 1, {{2, 0, 4, 24}}},
    {0x8002BFD8u, 0x8C450000u, 1, {{2, 0, 4, 32}}},
    {0x8002C29Cu, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x8002C2E4u, 0x8C420000u, 1, {{2, 0, 4, 20}}},
    {0x8002C32Cu, 0x8C420000u, 1, {{2, 0, 4, 32}}},
    {0x8002C378u, 0x8C450000u, 1, {{2, 0, 4, 44}}},
    {0x8002C594u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x8002C774u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x8002C988u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x8002CB58u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x8002CCB4u, 0x8C4F0018u, 1, {{2, 24, 3, 24}}},
    {0x8002D024u, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x8002D06Cu, 0x8C420000u, 1, {{2, 0, 4, 20}}},
    {0x8002D0B4u, 0x8C420000u, 1, {{2, 0, 4, 32}}},
    {0x8002D100u, 0x8C450000u, 1, {{2, 0, 4, 44}}},
    {0x8002D2A4u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x8002D484u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x8002D698u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x8002D868u, 0xE84E0000u, TABLE + 14, {{2, 0, 0, 0}}},
    {0x8002DDD8u, 0x8C420000u, 1, {{2, 0, 4, 8}}},
    {0x8002DE20u, 0x8C420000u, 1, {{2, 0, 4, 20}}},
    {0x8002DE68u, 0x8C420000u, 1, {{2, 0, 4, 32}}},
    {0x8002DEB4u, 0x8C450000u, 1, {{2, 0, 4, 44}}},
    {0x80031A10u, 0x8CC60000u, FACE, {{6, 0, 0, 0}, {11, 0, 0, 0}, {8, 0, 0, 0}, {9, 0, 0, 0}}},
    {0x80031A44u, 0x4B400006u, TEST, {{0}}},
    {0x80031AD8u, 0xACA6FFECu, FACE_QUAD, {{0, 0, 5, -20}, {0, 0, 5, -12}, {0, 0, 5, 4}, {0, 0, 5, -4}}},
    {0x80031B64u, 0xACA6FFECu, FACE_TRIANGLE, {{0, 0, 5, -20}, {0, 0, 5, -12}, {0, 0, 5, -4}}},
    {0x800322ECu, 0xA4AA0022u, 4, {{29, 264, 5, 8}, {29, 268, 5, 16}, {29, 276, 5, 24}, {29, 272, 5, 32}}},
    {0x800AFC88u, 0xE8AE0000u, TABLE + 14, {{5, 0, 0, 0}}},
    {0x800AFCD4u, 0xE90C0000u, TABLE + 12, {{8, 0, 0, 0}}},
    {0x800AFCD8u, 0xE92D0000u, TABLE + 13, {{9, 0, 0, 0}}},
    {0x800AFCDCu, 0xE94E0000u, TABLE + 14, {{10, 0, 0, 0}}},
    {0x800AFD00u, 0xE90E0000u, TABLE + 14, {{8, 0, 0, 0}}},
};
#define SITE_COUNT ((int)(sizeof SITES / sizeof SITES[0]))

/* The debug server and the menu run on threads of their own; everything else runs with the game. */
static atomic_int s_want;       /* the option; it takes effect at the next refresh */
static atomic_int s_follow_all; /* RR3D_GEOMETRY_ALL=1 for test runs: never by hand */
static atomic_int s_on;         /* PGXP runs */
static atomic_int s_by_hand;    /* SITES carry the corners; 0 = PGXP follows every load and store */
static PGXPNativeWord s_face[4]; /* corners of the face in work */
static int s_face_count;         /* how many of them are known */

static int by_hand(void) { return s_by_hand; }
int rr3d_geometry_on(void) { return s_on; }

static int capture(const uint32_t* from, PGXPNativeWord* words, int count) {
    uint32_t values[4];
    for (int i = 0; i < count; ++i) values[i] = psx_mod_read_word(from[i]);
    return pgxp_native_capture_words(from, values, words, (uint32_t)count);
}
static const Site* find(uint32_t address) {
    int low = 0, high = SITE_COUNT - 1;
    while (low <= high) {
        const int middle = (low + high) / 2;
        if (SITES[middle].address == address) return &SITES[middle];
        if (SITES[middle].address < address) low = middle + 1; else high = middle - 1;
    }
    return NULL;
}
static void observe(const struct CPUState* cpu, uint32_t address) {
    const Site* s = find(address);
    PGXPNativeWord words[4];
    uint32_t from[4], to[4];
    if (!s) return;
    for (int i = 0; i < 4; ++i) {
        from[i] = cpu->gpr[s->corners[i].from] + (uint32_t)(int32_t)s->corners[i].from_offset;
        to[i] = cpu->gpr[s->corners[i].to] + (uint32_t)(int32_t)s->corners[i].to_offset;
    }
    if (s->kind >= TABLE) {
        const uint8_t r = (uint8_t)(s->kind - TABLE);
        if (!pgxp_store_flagged_gte_sxy(from[0], r, cpu->gte_data[r], cpu->gte_data[r])) pgxp_invalidate_word(from[0]);
    } else if (s->kind == AREA) {
        s_face_count = capture(from, s_face, 3) ? 3 : 0;
    } else if (s->kind == TEST) {
        /* Only now: moving a corner into the GTE makes PGXP forget the exact place in that register. */
        for (uint32_t i = 0; s_face_count && i < 3; ++i) (void)pgxp_native_import_sxy(SXY0 + i, &s_face[i]);
    } else if (s->kind == FACE) {
        /* The fourth corner of a triangle is no address, so it is asked for on its own. */
        s_face_count = capture(from, s_face, 3) ? 3 : 0;
        if (s_face_count && capture(from + 3, s_face + 3, 1)) s_face_count = 4;
    } else if (s->kind == FACE_QUAD || s->kind == FACE_TRIANGLE) {
        const int count = s->kind == FACE_QUAD ? 4 : 3;
        if (s_face_count >= count) (void)pgxp_native_publish_words(to, s_face, (uint32_t)count);
        s_face_count = 0;
    } else if (capture(from, words, s->kind)) {
        (void)pgxp_native_publish_words(to, words, s->kind);
    }
}

static void carry(void) {
    const int hand = s_on && !s_follow_all && psx_mod_read_byte(MODE) == 1 && !psx_mod_read_byte(WARM_UP);
    if (hand == s_by_hand) return;
    s_by_hand = hand;
    s_face_count = 0;
    pgxp_set_manual_transport(hand);
}
static void refresh(void) { /* once a refresh */
    const int want = s_want;
    if (s_on != want) {
        s_on = want;
        gte_geometry_correction_set(want);
        gpu_texture_correction_set(want);
        pgxp_set_culling(want);
    }
    carry();
}
static void loaded(void) { /* a savestate was loaded */
    s_face_count = 0;
    carry();
}
static void choose(void) {
    s_want = psx_mod_option_bool(!psx_mod_option_is("geometry", "original"), "RR3D_GEOMETRY");
}
/* The game leaves out faces that point away by the sign of their whole-pixel area. At exact places that sign is wrong
 * for thin faces, so ask for the test on the exact places too. */
static void activate(void) {
    s_follow_all = psx_mod_option_bool(0, "RR3D_GEOMETRY_ALL");
    s_by_hand = 0;
    s_face_count = 0;
    pgxp_set_manual_transport(0);
    choose();
    s_on = (int)s_want;
    if (s_on) pgxp_mod_request(1, 0, 1);
}
static int option_changed(const char* option_id, const char* value) {
    (void)option_id; (void)value;
    choose();
    return 1;
}
static int command(const char* args, char* reply, int cap) {
    if (args && !strcmp(args, "on")) s_want = 1;
    if (args && !strcmp(args, "off")) s_want = 0;
    if (args && !strcmp(args, "all")) s_follow_all = 1;
    if (args && !strcmp(args, "hand")) s_follow_all = 0;
    if (!reply || cap <= 0) return 0;
    const int n = snprintf(reply, (size_t)cap, "{\"on\":%d,\"by_hand\":%d}", (int)s_on, (int)s_by_hand);
    return n < cap ? n : cap - 1;
}

PSX_MOD_CONSTRUCTOR(rr3d_register_geometry) {
    (void)psx_mod_register_command("rr3d_geometry", command);
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_option_changed_plugin(ID, option_changed);
    (void)psx_mod_register_savestate_plugin(ID, loaded);
    (void)psx_mod_register_vblank_plugin(ID, refresh);
    for (int i = 0; i < SITE_COUNT; ++i)
        (void)psx_game_register_pgxp_instruction(SITES[i].address, SITES[i].instruction, observe, by_hand);
}
