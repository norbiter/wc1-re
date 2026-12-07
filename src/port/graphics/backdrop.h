/* Fork-only: backdrop.c. */
#ifndef SDL_PORT_BACKDROP_H
#define SDL_PORT_BACKDROP_H

#ifdef __cplusplus
extern "C" {
#endif

struct Shape;
struct Viewport;
void SdlFineBackdropEnable(void);
int SdlFineBackdropEnabled(void);
void SdlFineBackdropNoteShape(short obj, short shapeId);
int SdlFineBackdropDraw(const struct Viewport *viewport, short obj, float x,
                        float y, struct Shape *shape, short frame,
                        short angle, short scale, short flip);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_BACKDROP_H */
