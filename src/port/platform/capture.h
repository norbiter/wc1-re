/* Fork-only: capture.c. */
#ifndef SDL_PORT_CAPTURE_H
#define SDL_PORT_CAPTURE_H

#include <SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Headless capture for automated testing (capture.c). */
void SdlCaptureInitialize(void);
void SdlCaptureServiceInput(void);
int SdlCaptureHiddenWindow(void);
int SdlCaptureFrameWanted(void);
void SdlCaptureFrameRgb(const unsigned char *rgb, int width, int height);
void SdlCaptureFrameArgb(const Uint32 *pixels, int width, int height);
void SdlCaptureAudio(const unsigned char *samples, unsigned int bytes);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_CAPTURE_H */
