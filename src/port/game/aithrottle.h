/* Fork-only: aithrottle.c. */
#ifndef SDL_PORT_AITHROTTLE_H
#define SDL_PORT_AITHROTTLE_H

#ifdef __cplusplus
extern "C" {
#endif

void SdlAiThrottleEnable(int ships);
void SdlAiThrottleBeginTick(void);
int SdlAiThrottleDefers(short obj);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_AITHROTTLE_H */
