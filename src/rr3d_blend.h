/* Road Rash 3D: values halfway between two race steps.
 * Nothing here touches the game's memory. */
#ifndef RR3D_BLEND_H
#define RR3D_BLEND_H

#include <math.h>
#include <stdint.h>

/* Farther than this in one step is not movement but a new place (positions have 10 fraction bits). */
#define RR3D_FAR (400 << 10)

/* Widen before subtracting. Odd distances round toward the previous position. */
static inline int32_t rr3d_half(int32_t before, int32_t now) {
    return (int32_t)(before + ((int64_t)now - before) / 2);
}

static inline int rr3d_near(const int32_t before[3], const int32_t now[3]) {
    for (int i = 0; i < 3; i++) {
        const int64_t d = (int64_t)now[i] - before[i];
        if (d > RR3D_FAR || d < -RR3D_FAR) return 0;
    }
    return 1;
}

/* The rotation halfway between two rotations (3 x 3, 4096 = 1.0), row by row and back to full length.
 * 1 = OUT is halfway, 0 = nothing turned, -1 = turned by more than 37 degrees: a cut or a fall, show it as it is. */
static inline int rr3d_half_rotation(const int16_t before[9], const int16_t now[9], int16_t out[9]) {
    int turned = 0;
    for (int k = 0; k < 9; k++) turned |= before[k] != now[k];
    if (!turned) return 0;
    for (int row = 0; row < 9; row += 3) {
        double sum[3], length = 0, dot = 0;
        for (int j = 0; j < 3; j++) {
            sum[j] = (double)before[row + j] + now[row + j];
            length += sum[j] * sum[j];
            dot += (double)before[row + j] * now[row + j];
        }
        /* A positive dot product also rules out a zero sum before normalization. */
        if (dot < 0.8 * 4096.0 * 4096.0) return -1;
        length = 4096.0 / sqrt(length);
        for (int j = 0; j < 3; j++) {
            const double x = sum[j] * length;
            out[row + j] = (int16_t)(x < 0 ? x - .5 : x + .5);
        }
    }
    return 1;
}

/* A heading (4096 = one turn) halfway along the short way round. */
static inline uint32_t rr3d_half_heading(uint32_t before, uint32_t now) {
    int d = (int)((now - before) & 4095u);
    if (d > 2048) d -= 4096;
    return (now - (uint32_t)(d / 2)) & 4095u;
}

#endif
