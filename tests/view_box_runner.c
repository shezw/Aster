/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "box.h"
#include "test_memory.h"
#include <math.h>
int main(int argc,char **argv)
{
    CHECK(argc==7); TestMemory memory={0}; Aster *a=test_instance(&memory);
    CssSheet *sheet; OK(css_declarations_parse(a,argv[1],strlen(argv[1]),&sheet));
    CssCascade *cascade; OK(css_cascade_create(a,&cascade));
    OK(css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,sheet->declarations,sheet->declaration_count,0,false));
    CssCascadeResult *result; OK(css_cascade_resolve(cascade,NULL,&result));
    CssComputeEnvironment environment={.width=800,.height=480}; CssComputed *style;
    OK(css_computed_create(a,result,NULL,NULL,&environment,&style));
    css_cascade_result_destroy(result); css_cascade_destroy(cascade); css_sheet_destroy(sheet);
    double width=strtod(argv[2],NULL),height=strtod(argv[3],NULL),content=strtod(argv[6],NULL);
    ViewBox box; size_t calls=memory.calls;
    OK(view_box_width(style,width,height,100,180,atoi(argv[4])!=0,atoi(argv[5])!=0,&box));
    view_box_height(style,height,content,&box); CHECK(calls==memory.calls);
    printf("{\"width\":%.9g,\"height\":%.9g,\"x\":%.9g,\"definite\":%s}\n",view_box_border_width(&box),view_box_border_height(&box),box.margin[VIEW_LEFT],box.height_definite ? "true" : "false");
    css_computed_destroy(style); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks); return 0;
}
