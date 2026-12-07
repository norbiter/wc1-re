/* Fork-only: inputcurve.c. */
#ifndef SDL_PORT_INPUTCURVE_H
#define SDL_PORT_INPUTCURVE_H

#include <SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

void SdlMouseCurveEnable(int percent);
int SdlMouseCurveActive(void);
short SdlMouseCurveStep(short offset, int vertical);
void SdlJoystickCurveEnable(int percent);
int SdlJoystickCurveActive(void);
Sint16 SdlJoystickCurveAxis(Sint16 raw);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_INPUTCURVE_H */
