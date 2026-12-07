/* Fork-only: finehud.c. */
#ifndef SDL_PORT_FINEHUD_H
#define SDL_PORT_FINEHUD_H

#ifdef __cplusplus
extern "C" {
#endif

struct Shape;
struct Viewport;
void SdlFineHudEnable(void);
int SdlFineHudActive(void);
int SdlFineHudDrawMark(const struct Viewport *viewport, float x, float y,
                       struct Shape *shape, short frame, short colour);
int SdlFineHudDrawBox(const struct Viewport *viewport, short left, short top,
                      short right, short bottom, int solid,
                      unsigned char colour);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_FINEHUD_H */
