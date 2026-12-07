/* Fork-only: hitsphere.c. */
#ifndef SDL_PORT_HITSPHERE_H
#define SDL_PORT_HITSPHERE_H

#ifdef __cplusplus
extern "C" {
#endif

struct Viewport;
void SdlHitSphereEnable(void);
int SdlHitSphereEnabled(void);
void SdlHitSphereDraw(struct Viewport *viewport, short obj, float centerX,
                      float centerY);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_HITSPHERE_H */
