/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_POSIX_H
#define ASTER_POSIX_H
#include "aster/aster.h"
AsterPlatform aster_posix_platform(void);
/* Apply ASTER_DISABLE_PAGE_TEXT_SELECTION from the process environment.
 * Unset keeps the caller's value. Accepts exactly "0" or "1". */
AsterStatus aster_posix_apply_environment(AsterConfig *);
#endif
