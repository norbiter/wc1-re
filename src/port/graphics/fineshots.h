/* Fork-only: fineshots.c. */
#ifndef SDL_PORT_FINESHOTS_H
#define SDL_PORT_FINESHOTS_H

#ifdef __cplusplus
extern "C" {
#endif

struct Shape;
struct Viewport;
void SdlFineShotsEnable(void);
int SdlFineShotDraw(const struct Viewport *viewport, short obj, float x,
                    float y, struct Shape *shape, short frame, short angle,
                    short scale, short flip);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_FINESHOTS_H */
