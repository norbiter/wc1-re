/* Fork-only: npcfuel.c. */
#ifndef SDL_PORT_NPCFUEL_H
#define SDL_PORT_NPCFUEL_H

#ifdef __cplusplus
extern "C" {
#endif

void SdlNpcFuelEnable(void);
void SdlLowEnemyFuelEnable(void);
void SdlLowEnemyFuelTrim(short obj, short type);
int SdlNpcFuelEmpty(short obj);
void SdlNpcFuelAfterburnerTick(short obj);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_NPCFUEL_H */
