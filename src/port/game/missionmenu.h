/* Fork-only: missionmenu.c. */
#ifndef SDL_PORT_MISSIONMENU_H
#define SDL_PORT_MISSIONMENU_H

#ifdef __cplusplus
extern "C" {
#endif

void SdlMissionMenuEnable(void);
int SdlMissionMenuRequested(void);
struct CampaignState;
void SdlMissionMenuRun(struct CampaignState *campaign);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_MISSIONMENU_H */
