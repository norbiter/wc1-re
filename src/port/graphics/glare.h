/* Fork-only: glare.c. */
#ifndef SDL_PORT_GLARE_H
#define SDL_PORT_GLARE_H

#ifdef __cplusplus
extern "C" {
#endif

struct Viewport;
void SdlGlareEnable(void);
void SdlGlareBeginFrame(void);
float SdlGlareSilhouette(float x, float y, float radius, float direction[3],
                         float colour[3]);
void SdlGlareCoverPoint(float x, float y, float halfExtent);
void SdlGlareDraw(const struct Viewport *viewport);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_GLARE_H */
