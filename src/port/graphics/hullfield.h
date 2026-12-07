/* Fork-only: hullfield.c. */
#ifndef SDL_PORT_HULLFIELD_H
#define SDL_PORT_HULLFIELD_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct HullField HullField;
const HullField *SdlGetHullField(int type);
float SdlSampleHullField(const HullField *field, float x, float y,
                         float z);
float SdlGetHullFieldCell(const HullField *field);
float SdlGetHullFieldRadius(const HullField *field);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_HULLFIELD_H */
