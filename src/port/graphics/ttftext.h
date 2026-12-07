/* Fork-only: ttftext.c. */
#ifndef SDL_PORT_TTFTEXT_H
#define SDL_PORT_TTFTEXT_H

#ifdef __cplusplus
extern "C" {
#endif

struct TextContext;
void SdlTtfTextEnable(void);
void SdlTtfTextBeginGlyph(const struct TextContext *context,
                          unsigned char character, int height, int width,
                          int y);
void SdlTtfTextEndGlyph(const struct TextContext *context);

#ifdef __cplusplus
}
#endif

#endif /* SDL_PORT_TTFTEXT_H */
