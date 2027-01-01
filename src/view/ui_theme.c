/* Aster | Native palettes shared by form controls, selections and overlays.
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "ui_theme.h"

static const AsterUiTheme web_light = {
    .background        = {255,255,255,255},
    .surface           = {245,245,245,255},
    .surface_recessed  = {230,230,230,255},
    .outline           = {175,175,175,255},
    .outline_strong    = {118,118,118,255},
    .on_surface        = {  0,  0,  0,255},
    .on_surface_muted  = { 96, 96, 96,255},
    .primary           = { 20,105,223,255},
    .on_primary        = {255,255,255,255},
    .primary_hover     = {  0, 92,200,255},
    .primary_pressed   = {  0, 66,152,255},
    .primary_tint      = {186,214,255,255},
    .focus_ring        = { 20,105,223, 77},
    .top_highlight     = {255,255,255,230},
    .primary_highlight = {255,255,255, 56},
    .backdrop          = {  0,  0,  0, 46},
    .shadow            = {  0,  0,  0, 25},
    .scrollbar_track   = {  0,  0,  0,  0},
    .scrollbar_thumb   = {128,128,128,190},
    .spin_idle_bg      = {239,239,239,255},
    .spin_hover_bg     = {220,220,220,255},
    .spin_pressed_bg   = {190,190,190,255},
    .spin_idle_ink     = { 85, 85, 85,255},
    .spin_hover_ink    = {  0,  0,  0,255},
    .spin_pressed_ink  = {  0,  0,  0,255},
    .success           = { 22,128, 62,255},
    .warning           = {183, 97,  0,255},
    .danger            = {192, 32, 32,255},
};

static const AsterUiTheme web_dark = {
    .background        = { 24, 24, 24,255},
    .surface           = { 41, 41, 41,255},
    .surface_recessed  = { 64, 64, 64,255},
    .outline           = {112,112,112,255},
    .outline_strong    = {153,153,153,255},
    .on_surface        = {255,255,255,255},
    .on_surface_muted  = {180,180,180,255},
    .primary           = {138,180,248,255},
    .on_primary        = { 18, 18, 18,255},
    .primary_hover     = {174,203,250,255},
    .primary_pressed   = {102,157,246,255},
    .primary_tint      = { 26, 54, 93,255},
    .focus_ring        = {138,180,248, 90},
    .top_highlight     = {255,255,255, 16},
    .primary_highlight = {255,255,255, 72},
    .backdrop          = {  0,  0,  0,124},
    .shadow            = {  0,  0,  0, 96},
    .scrollbar_track   = {  0,  0,  0,  0},
    .scrollbar_thumb   = {164,164,164,190},
    .spin_idle_bg      = { 64, 64, 64,255},
    .spin_hover_bg     = { 85, 85, 85,255},
    .spin_pressed_bg   = {112,112,112,255},
    .spin_idle_ink     = {210,210,210,255},
    .spin_hover_ink    = {255,255,255,255},
    .spin_pressed_ink  = {255,255,255,255},
    .success           = { 94,197,132,255},
    .warning           = {255,179, 71,255},
    .danger            = {255,115,115,255},
};

/* White Porcelain & Imperial Kiln Celadon (#2F6973) */
static const AsterUiTheme celadon_light = {
    .background        = {244, 245, 243, 255}, /* #F4F5F3 */
    .surface           = {253, 253, 252, 255}, /* #FDFDFC */
    .surface_recessed  = {233, 236, 234, 255}, /* #E9ECEA */
    .outline           = {215, 220, 216, 255}, /* #D7DCD8 */
    .outline_strong    = {176, 185, 180, 255}, /* #B0B9B4 */
    .on_surface        = { 30,  35,  33, 255}, /* #1E2321 */
    .on_surface_muted  = {100, 109, 105, 255}, /* #646D69 */
    .primary           = { 47, 105, 115, 255}, /* #2F6973 */
    .on_primary        = {253, 253, 252, 255}, /* #FDFDFC */
    .primary_hover     = { 37,  85,  94, 255}, /* #25555E */
    .primary_pressed   = { 28,  67,  74, 255}, /* #1C434A */
    .primary_tint      = {229, 239, 241, 255}, /* #E5EFF1 */
    .focus_ring        = { 47, 105, 115,  77}, /* #2F6973 @ 30% */
    .top_highlight     = {255, 255, 255, 230}, /* white @ 90% */
    .primary_highlight = {255, 255, 255,  56}, /* white @ 22% */
    .backdrop          = { 30,  35,  33,  46}, /* #1E2321 @ 18% */
    .shadow            = { 30,  35,  33,  18}, /* #1E2321 @ ~7% */
    .scrollbar_track   = {  0,   0,   0,   0}, /* transparent */
    .scrollbar_thumb   = {191, 199, 194, 235}, /* #BFC7C2 */
    .spin_idle_bg      = {253, 253, 252, 255}, /* #FDFDFC */
    .spin_hover_bg     = {233, 236, 234, 255}, /* #E9ECEA */
    .spin_pressed_bg   = { 47, 105, 115, 255}, /* #2F6973 */
    .spin_idle_ink     = {100, 109, 105, 255}, /* #646D69 */
    .spin_hover_ink    = { 30,  35,  33, 255}, /* #1E2321 */
    .spin_pressed_ink  = {253, 253, 252, 255}, /* #FDFDFC */
    .success           = { 46, 130, 110, 255}, /* #2E826E */
    .warning           = {217, 138,  43, 255}, /* #D98A2B */
    .danger            = {198,  61,  48, 255}, /* #C63D30 */
};

/* Tenmoku Black Glaze & Pale Jade Celadon (#6EB0BC) */
static const AsterUiTheme celadon_dark = {
    .background        = { 20,  23,  22, 255}, /* #141716 */
    .surface           = { 29,  34,  32, 255}, /* #1D2220 */
    .surface_recessed  = { 15,  18,  17, 255}, /* #0F1211 */
    .outline           = { 47,  54,  51, 255}, /* #2F3633 */
    .outline_strong    = { 82,  94,  89, 255}, /* #525E59 */
    .on_surface        = {238, 241, 239, 255}, /* #EEF1EF */
    .on_surface_muted  = {151, 162, 157, 255}, /* #97A29D */
    .primary           = {110, 176, 188, 255}, /* #6EB0BC */
    .on_primary        = { 20,  23,  22, 255}, /* #141716 */
    .primary_hover     = {130, 190, 202, 255}, /* #82BECA */
    .primary_pressed   = { 90, 154, 166, 255}, /* #5A9AA6 */
    .primary_tint      = { 30,  46,  49, 255}, /* #1E2E31 */
    .focus_ring        = {110, 176, 188,  90}, /* #6EB0BC @ 35% */
    .top_highlight     = {255, 255, 255,  16}, /* white @ 6% */
    .primary_highlight = {255, 255, 255,  72}, /* white @ 28% */
    .backdrop          = { 10,  12,  11, 124}, /* #0A0C0B @ 48% */
    .shadow            = {  0,   0,   0,  96}, /* black @ 38% */
    .scrollbar_track   = {  0,   0,   0,   0}, /* transparent */
    .scrollbar_thumb   = { 82,  94,  89, 225}, /* #525E59 */
    .spin_idle_bg      = { 29,  34,  32, 255}, /* #1D2220 */
    .spin_hover_bg     = { 47,  54,  51, 255}, /* #2F3633 */
    .spin_pressed_bg   = {110, 176, 188, 255}, /* #6EB0BC */
    .spin_idle_ink     = {151, 162, 157, 255}, /* #97A29D */
    .spin_hover_ink    = {238, 241, 239, 255}, /* #EEF1EF */
    .spin_pressed_ink  = { 20,  23,  22, 255}, /* #141716 */
    .success           = { 88, 181, 155, 255}, /* #58B59B */
    .warning           = {230, 164,  76, 255}, /* #E6A44C */
    .danger            = {224, 107,  94, 255}, /* #E06B5E */
};

const AsterUiTheme *aster_ui_theme_for_style(const AsterView *v, const CssComputed *style)
{
    bool dark = aster_ui_style_is_dark(v, style);
    if (v && css_document_uses_celadon(v->styles))
        return dark ? &celadon_dark : &celadon_light;
    return dark ? &web_dark : &web_light;
}
