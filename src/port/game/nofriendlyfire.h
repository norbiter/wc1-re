/* Fork-only: nofriendlyfire.c. */
#ifndef SDL_PORT_NOFRIENDLYFIRE_H
#define SDL_PORT_NOFRIENDLYFIRE_H

#ifdef __cplusplus
extern "C" {
#endif

void SdlNoFriendlyFireEnable(void);
int SdlNoFriendlyFireSpares(short attacker, short victim);
int SdlNoFriendlyFireBlocks(short obj, short partner);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_NOFRIENDLYFIRE_H */
