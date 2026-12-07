/* Fork-only: shieldflash.c. */
#ifndef SDL_PORT_SHIELDFLASH_H
#define SDL_PORT_SHIELDFLASH_H

#ifdef __cplusplus
extern "C" {
#endif

struct Viewport;
void SdlShieldFlashEnable(void);
int SdlShieldFlashEnabled(void);
void SdlShieldFlashStart(short attacker, short victim);
void SdlShieldFlashDraw(struct Viewport *viewport, short obj, float centerX,
                        float centerY);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_SHIELDFLASH_H */
