/* Fork-only: gunrange.c. */
#ifndef SDL_PORT_GUNRANGE_H
#define SDL_PORT_GUNRANGE_H

#ifdef __cplusplus
extern "C" {
#endif

struct Shape;
struct Viewport;
void SdlGunRangeEnable(void);
int SdlGunRangeActive(void);
void SdlDrawCrosshair(struct Viewport *viewport, short x, short y,
                      struct Shape *shape);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_GUNRANGE_H */
