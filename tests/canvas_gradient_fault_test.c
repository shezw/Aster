/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define ASTER_CANVAS_IMAGE_FAULT_TEST
#include "canvas_web_fault_test.c"
int main(int argc,char **argv)
{
    CHECK(argc==3);AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    fault_phase(argv[1],backend,0); /* includes binding install and recovery */
    fault_phase(argv[1],backend,15);fault_phase(argv[1],backend,16);
    puts("PASS gradient creation/stops/styles, save/restore, draw and reset failure sweeps");return 0;
}
