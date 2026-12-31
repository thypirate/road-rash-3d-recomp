/* Road Rash 3D: what src/rr3d_smooth.c and src/rr3d_riders.c share. */
#ifndef RR3D_SMOOTH_H
#define RR3D_SMOOTH_H

#include <stdint.h>

/* rr3d_smooth.c: 1 = a race runs with Smooth Motion */
int rr3d_smooth_active(void);
/* rr3d_smooth.c: a word of an object as the picture in preparation shows it (halfway between two steps, or as it is) */
int32_t rr3d_shown_word(uint32_t address);

/* rr3d_riders.c */
void rr3d_riders_register(const char* id);
/* The race, its RAM or the option changed: what was shown before no longer counts. */
void rr3d_riders_forget(void);
/* The scene is drawn: the race gets the poses of the game back. */
void rr3d_riders_drawn(void);
/* A new picture: the riders are next. */
void rr3d_riders_picture(void);
unsigned long long rr3d_riders_fades(void);

#endif
