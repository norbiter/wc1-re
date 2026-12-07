/* Fork-only: dust.c. */
#ifndef SDL_PORT_DUST_H
#define SDL_PORT_DUST_H

#ifdef __cplusplus
extern "C" {
#endif

struct Viewport;
void SdlDustEnable(void);
int SdlDustHidesObject(short obj);
void SdlDustDraw(struct Viewport *viewport);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_DUST_H */
