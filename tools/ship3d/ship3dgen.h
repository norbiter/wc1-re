/* Fork-only: point-cloud models of the Wing Commander 1 ships and asteroids,
 * carved from the game's own sprites (tools/ship3d/README.md).
 *
 * Writes <out>/<NAME>.ply and <NAME>.light for every model the SDL port's
 * --ship3d and --rock3d draw.  Plain C99 with libc and libm only. */
#ifndef SHIP3DGEN_H
#define SHIP3DGEN_H

#include <stdio.h>

/* The models, in build order: "SHIP.V04" .. "SHIPTYPE.V14", then
 * "OBJECTS.VGA" for the two rocks.  NULL-terminated. */
extern const char *const kShip3dModels[];

/* Build one model (a name from kShip3dModels) from the GAMEDAT folder into
 * the existing folder out.  Progress and errors go to log.  Returns 0 on
 * success. */
int Ship3dBuildModel(const char *gamedat, const char *out, const char *name,
                     FILE *log);

#endif
