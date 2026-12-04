/* Aster | Desktop terminal console | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_HOST_CONSOLE_H
#define ASTER_HOST_CONSOLE_H
#include "aster/script.h"
#include "aster/graphics.h"
typedef struct HostConsole HostConsole;
char *host_console_default_app(void);
void host_console_capture_frame(HostConsole *,AsterDrawTarget);
HostConsole *host_console_open(void);
bool host_console_interactive(const HostConsole *);
AsterStatus host_console_poll(HostConsole *,AsterScript *,bool *quit);
void host_console_close(HostConsole *);
#endif
