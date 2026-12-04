/* Aster | A S T E R | 2026-11-23
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TEST_ICON_FIXTURE_H
#define ASTER_TEST_ICON_FIXTURE_H
/* At 40 px AsterIcons has a 40 px home ligature. Its four cmap
 * glyphs each have a nominal advance of 12 px. PUA icons stay 40 px. */
enum { ICON_HOME_WIDTH_40 = MCU_OPTIMIZE ? 48 : 40 };
#endif
