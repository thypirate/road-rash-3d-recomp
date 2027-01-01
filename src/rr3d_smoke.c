/* Road Rash 3D: soft tyre smoke (part of rr3d.enhancement.geometry).
 *
 * A puff of smoke is a very small picture that the game enlarges many times. At a higher resolution its few pixels
 * become large blocks with hard edges. Here the packets of each puff are marked, and the framework blends between the
 * pixels of those packets only. Roads, bikes and text stay sharp. The game's memory stays as it is. */
#include <stdint.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "rr3d_geometry.h"

#define ID "rr3d.geometry"
#define PICTURE 0x800C22A8u    /* pointer: the picture in work */
#define NEXT_PACKET 0x21758u   /* in it, a pointer: where the next drawing packet goes */
#define PACKET_SIZE 40u        /* a quad with a picture: GP0 2Ch to 2Fh */
#define PUFF_PACKETS 16u       /* more than any puff has */

static uint32_t s_first; /* packets of the puff in work start here; 0 = no puff */

static uint32_t next_packet(void) { return psx_mod_read_word(psx_mod_read_word(PICTURE) + NEXT_PACKET); }

/* 0x800332B0: one puff */
static void puff(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    s_first = rr3d_geometry_on() ? next_packet() : 0;
}
/* 0x80033D40, lw v0,16(sp): back from it. All packets since then are quads of this puff. */
static void puff_done(struct CPUState* cpu, uint32_t address) {
    const uint32_t first = s_first;
    (void)cpu; (void)address;
    s_first = 0;
    if (!first) return;
    const uint32_t size = next_packet() - first;
    if (size > PUFF_PACKETS * PACKET_SIZE || size % PACKET_SIZE) return;
    for (uint32_t at = 0; at < size; at += PACKET_SIZE)
        if (psx_mod_read_byte(first + at + 7u) >> 2 == 0x2Cu >> 2) psx_mod_tag_soft_primitive(first + at, 1);
}
static void loaded(void) { s_first = 0; } /* a savestate was loaded */

PSX_MOD_CONSTRUCTOR(rr3d_register_smoke) {
    (void)psx_mod_register_savestate_plugin(ID, loaded);
    (void)psx_mod_register_function_entry_plugin(ID, 0x800332B0u, puff);
    (void)psx_mod_register_instruction_plugin(ID, 0x80033D40u, 0x8FA20010u, puff_done);
}
