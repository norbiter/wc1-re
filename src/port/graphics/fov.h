/* Fork-only: fov.c. */
#ifndef SDL_PORT_FOV_H
#define SDL_PORT_FOV_H

#ifdef __cplusplus
extern "C" {
#endif

void SdlFovSet(int degrees);
int SdlFovFocalFixed(void);
float SdlFovFocal(void);
int SdlFovKeepVisibleScale(int screenScale, int objectScale, int distance);
int SdlFovLockRadiusSquared(void);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_FOV_H */
