/* Fork-only: aspectless.c. */
#ifndef SDL_PORT_ASPECTLESS_H
#define SDL_PORT_ASPECTLESS_H

#ifdef __cplusplus
extern "C" {
#endif

struct Viewport;
void SdlAspectlessEnable(void);
void SdlAspectlessGetAllocationMargins(const struct Viewport *viewport,
                                       int *marginX, int *marginY);
void SdlAspectlessAdoptSpaceBuffer(const struct Viewport *viewport,
                                   int marginX, int marginY);
int *SdlAspectlessReleaseRows(int *rowOffsets);
int SdlAspectlessClearSpaceBuffer(const struct Viewport *viewport,
                                  short colour);
int SdlAspectlessViewCone(void);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_ASPECTLESS_H */
