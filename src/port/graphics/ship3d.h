/* Fork-only: ship3d.c. */
#ifndef SDL_PORT_SHIP3D_H
#define SDL_PORT_SHIP3D_H

#ifdef __cplusplus
extern "C" {
#endif

struct Viewport;
void SdlShip3dSetDirectory(const char *directory);
void SdlShip3dEnable(const char *directory);
int SdlShip3dHasModels(const char *directory, int rocks);
int SdlShip3dEnabled(void);
void SdlShip3dEnableTrueColour(void);
void SdlRock3dEnable(void);
int SdlShip3dDraw(struct Viewport *viewport, short obj, float centerX,
                  float centerY);
void SdlShip3dShutdown(void);
void SdlShip3dComputeBasis(short obj, float basis[3][3]);
/* Where SdlShip3dDraw takes an object's orientation from.  Flight keeps the
 * default; scenes that pose their actors by sprite frame instead of by
 * orientation vectors select one of the others and restore the default. */
enum {
    SHIP3D_POSE_ORIENTATION = 0, /* the object's right/up/forward vectors */
    SHIP3D_POSE_SPRITE_VIEW = 1, /* its sprite frame, flip and screen angle */
    SHIP3D_POSE_SPRITE_ONLY = 2  /* no model: draw the scene's own sprite */
};
void SdlShip3dSetPoseSource(short obj, int source);
int SdlShip3dGetPoints(int type, const float **xyz, int *stride, int *count);
const unsigned char *SdlGetPaletteQuads(void);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_SHIP3D_H */
