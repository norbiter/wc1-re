/* Fork-only: backdroplight.c. */
#ifndef SDL_PORT_BACKDROPLIGHT_H
#define SDL_PORT_BACKDROPLIGHT_H

#ifdef __cplusplus
extern "C" {
#endif

void SdlBackdropLightEnable(void);
void SdlBackdropLightNoteObject(short obj, short shapeId,
                                short definitionIndex);
short SdlBackdropLightTurnSprite(short obj, short angle);
int SdlBackdropLightCamera(float light[3]);
void SdlBackdropLightTrack(void);
int SdlBackdropGlareSun(float camera[3], short *shapeId, int *size);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_BACKDROPLIGHT_H */
