/* Road Rash 3D: steady drawing order of bikes and riders (part of rr3d.enhancement.geometry).
 *
 * The console has no depth buffer. The game puts every face into one of about 500 depth steps and draws them from far
 * to near. A step near the camera is 8 units deep, a bike about 120. The borders of the steps stand still in the world,
 * so a bike that moves by one unit takes some of its faces over a border and leaves others behind. For a single picture
 * the seat then covers the tail, or a pipe the fork: the bike flickers. The console does the same.
 *
 * Here the steps move with the bike: a face gets its step from its distance to the middle of the bike, and the bike as
 * a whole goes to the step of its middle. A face also keeps its step until it has left it by half a step. A rider uses
 * the middle of the own bike, so that the two do not change places. Only the drawing order changes, by a step or so. */
#include <math.h>
#include <stdint.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "rr3d_geometry.h"

#define ID "rr3d.geometry"
#define BIKES 0x800C5F28u
#define BIKE_SIZE 0x4ACu
#define RIDERS 0x800CB348u
#define RIDER_SIZE 0x26Cu
#define COUNT 18u             /* bikes, and as many riders: rider n rides bike n */
#define FACES 256             /* of one object; the finest have 155 */
#define STEP_BASE 0x800C21B4u /* depth of step 0 */
#define STEP_SHIFT 0x800C22E0u /* a step is 1 << this deep */
#define GTE_TRZ 7             /* control register: depth of the middle of the model part in work */
#define LEAVE 1.0             /* steps from the middle of its step at which a face changes: 0.5 = at once */

typedef struct { uint32_t face, picture; int step; } Face;
typedef struct { uint32_t picture; int faces; double middle; Face face[FACES]; } Object;

static Object s_objects[2 * COUNT]; /* bikes, then riders */
static uint32_t s_picture = 2;      /* so that nothing counts as drawn in the picture before */

static int object_of(uint32_t address) {
    if (address >= BIKES && address < BIKES + COUNT * BIKE_SIZE) return (int)((address - BIKES) / BIKE_SIZE);
    if (address >= RIDERS && address < RIDERS + COUNT * RIDER_SIZE)
        return (int)(COUNT + (address - RIDERS) / RIDER_SIZE);
    return -1;
}

/* 0x80031A2C, srav a0,v1,t6, once for each face of an object: v1 = depth of two corners added up, t6 = the shift that
 * makes a depth of it, s7 = the object, s2 = the face in the model. After this the game takes STEP_BASE off and shifts
 * by STEP_SHIFT, and it loads v1 anew. So a new v1 changes the step of this face and nothing else. */
static void face(struct CPUState* cpu, uint32_t address) {
    const int index = object_of(cpu->gpr[23]);
    const uint32_t model_face = cpu->gpr[18];
    (void)address;
    if (index < 0 || !rr3d_geometry_on()) return;
    const double unit = (double)(1u << (cpu->gpr[14] & 15u));
    const double size = (double)(1u << (psx_mod_read_word(STEP_SHIFT) & 15u));
    const double base = (double)(int32_t)psx_mod_read_word(STEP_BASE);
    Object* o = &s_objects[index];
    if (o->picture != s_picture) { /* its first face in this picture */
        const Object* bike = &s_objects[index % (int)COUNT];
        o->middle = bike->picture == s_picture ? bike->middle : 2.0 * (int32_t)cpu->gte_ctrl[GTE_TRZ] / unit;
        o->picture = s_picture;
        o->faces = 0;
    }
    if (o->faces == FACES) return;
    Face* f = &o->face[o->faces++];
    const double step = ((int32_t)cpu->gpr[3] / unit - o->middle) / size - 0.5;
    if (f->face != model_face || f->picture + 1u != s_picture || fabs(step - f->step) > LEAVE)
        f->step = (int)floor(step + 0.5);
    f->face = model_face;
    f->picture = s_picture;
    const double middle_step = floor((o->middle - base) / size + 0.5);
    cpu->gpr[3] = (uint32_t)(int32_t)(((middle_step + f->step) * size + base) * unit);
}

/* 0x80021E08, the sky: the first thing a race picture draws */
static void picture(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    s_picture++;
}

PSX_MOD_CONSTRUCTOR(rr3d_register_sort) {
    (void)psx_mod_register_function_entry_plugin(ID, 0x80021E08u, picture);
    (void)psx_mod_register_instruction_plugin(ID, 0x80031A2Cu, 0x01C32007u, face);
}
