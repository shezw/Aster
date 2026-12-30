/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define ASTER_CANVAS_IMAGE_FAULT_TEST
#include "canvas_web_fault_test.c"
int main(int argc,char **argv)
{
    CHECK(argc==3);AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
    for(unsigned phase=21;phase<=24;++phase)fault_phase(argv[1],backend,phase);
    puts("PASS Canvas font state, shaping/metrics, fill and gradient stroke allocation failure sweeps");return 0;
}
