/* Aster | A S T E R | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_OK_COLOR_H
#define ASTER_CSS_OK_COLOR_H
#ifdef __cplusplus
extern "C" {
#endif
void css_srgb_to_oklab(const float rgb[3],float lab[3]);
void css_oklab_to_surface(const float lab[3],float rgb[3]);
void css_oklch_to_oklab(const float lch[3],float lab[3]);
#ifdef __cplusplus
}
#endif
#endif
