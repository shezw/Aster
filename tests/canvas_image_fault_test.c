/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define ASTER_CANVAS_IMAGE_FAULT_TEST
#include "canvas_web_fault_test.c"
int main(int argc,char **argv)
{
    CHECK(argc==3);AsterBackend backend=(!strcmp(argv[2],"roman")?ASTER_ROMAN:(!strcmp(argv[2],"cairo")?ASTER_CAIRO:ASTER_THORVG));
#if SVG_ENABLE && XML_ENABLE
    fault_phase(argv[1],backend,13);
#endif
    fault_phase(argv[1],backend,14);
    puts("PASS image crop/vector allocation failures, old snapshot stability, reset and cleanup");return 0;
}
