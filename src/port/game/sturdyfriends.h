/* Fork-only: sturdyfriends.c. */
#ifndef SDL_PORT_STURDYFRIENDS_H
#define SDL_PORT_STURDYFRIENDS_H

#ifdef __cplusplus
extern "C" {
#endif

void SdlSturdyFriendsEnable(void);
void SdlSturdyFriendsBoost(short obj, short type);
int SdlIsProtectedObjectiveShip(short obj);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_STURDYFRIENDS_H */
