/* Fork-only: stars.c. */
#ifndef SDL_PORT_STARS_H
#define SDL_PORT_STARS_H

#ifdef __cplusplus
extern "C" {
#endif

struct Shape;
struct Viewport;
void SdlFineStarsEnable(void);
int SdlFineStarDraw(const struct Viewport *viewport, short obj, float x,
                    float y, struct Shape *shape, short frame);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_STARS_H */
