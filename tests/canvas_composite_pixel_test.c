/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../src/canvas/composite.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(v) do{if(!(v)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#v);exit(1);}}while(0)
static uint32_t random_value=1;
static uint32_t next(void){random_value^=random_value<<13;random_value^=random_value>>17;random_value^=random_value<<5;return random_value;}
static uint32_t color(void)
{unsigned a=next()&255;return (a<<24)|((next()%(a+1))<<16)|((next()%(a+1))<<8)|(next()%(a+1));}
/* Independent scalar oracle for backend pixel comparisons. */
static uint32_t canvas_composite_pixel(uint32_t source,uint32_t target,CanvasCompositeOperation op,uint8_t clip,bool opaque)
{
    if(!clip)return target;
    unsigned sa=source>>24,da=target>>24,fs=255,fd=255-sa;uint32_t result=0;
    switch(op){
    case CANVAS_SOURCE_IN:fs=da;fd=0;break;
    case CANVAS_SOURCE_OUT:fs=255-da;fd=0;break;
    case CANVAS_SOURCE_ATOP:fs=da;break;
    case CANVAS_DESTINATION_OVER:fs=255-da;fd=255;break;
    case CANVAS_DESTINATION_IN:fs=0;fd=sa;break;
    case CANVAS_DESTINATION_OUT:fs=0;break;
    case CANVAS_DESTINATION_ATOP:fs=255-da;fd=sa;break;
    case CANVAS_LIGHTER:fd=255;break;
    case CANVAS_COPY:fd=0;break;
    case CANVAS_XOR:fs=255-da;break;
    default:break;
    }
    for(unsigned shift=0;shift<32;shift+=8){
        unsigned s=(source>>shift)&255,d=(target>>shift)&255,value;
        if(shift<24 && op==CANVAS_MULTIPLY)value=(s*(255-da)+d*(255-sa)+s*d+127)/255;
        else if(shift<24 && op==CANVAS_SCREEN)value=s+d-(s*d+127)/255;
        else value=(s*fs+d*fd+127)/255;
        if(value>255)value=255;
        if(clip!=255)value=(value*clip+d*(255-clip)+127)/255;
        result|=value<<shift;
    }
    return opaque?result|UINT32_C(0xff000000):result;
}
int main(int argc,char **argv)
{
    if(argc==2&&!strcmp(argv[1],"--oracle")){
        unsigned mode,s,d,clip,opaque;
        while(scanf("%u %x %x %u %u",&mode,&s,&d,&clip,&opaque)==5){CHECK(mode<=CANVAS_SCREEN&&clip<=255&&opaque<=1);
            printf("%08x\n",canvas_composite_pixel(s,d,(CanvasCompositeOperation)mode,(uint8_t)clip,opaque!=0));}
        CHECK(feof(stdin));return 0;
    }
    CHECK(argc==1);
    for(unsigned i=0;i<10000;++i){uint32_t s=color(),d=color();
        CHECK(canvas_composite_pixel(s,d,CANVAS_COPY,255,false)==s);
        CHECK(canvas_composite_pixel(0,d,CANVAS_SOURCE_OVER,255,false)==d);
        CHECK(canvas_composite_pixel(s,0,CANVAS_SOURCE_IN,255,false)==0);
        CHECK(canvas_composite_pixel(s,0,CANVAS_SOURCE_OUT,255,false)==s);
        CHECK(canvas_composite_pixel(0,d,CANVAS_DESTINATION_IN,255,false)==0);
        CHECK(canvas_composite_pixel(0,d,CANVAS_DESTINATION_OUT,255,false)==d);
        uint32_t opaque=d|UINT32_C(0xff000000);
        CHECK(canvas_composite_pixel(UINT32_C(0xffffffff),opaque,CANVAS_MULTIPLY,255,false)==opaque);
        CHECK(canvas_composite_pixel(UINT32_C(0xff000000),opaque,CANVAS_SCREEN,255,false)==opaque);
        for(unsigned op=0;op<=CANVAS_SCREEN;++op){CHECK(canvas_composite_pixel(s,d,(CanvasCompositeOperation)op,0,false)==d);
            uint32_t out=canvas_composite_pixel(s,d,(CanvasCompositeOperation)op,(uint8_t)next(),false);
            for(unsigned shift=0;shift<24;shift+=8)CHECK(((out>>shift)&255)<=(out>>24));
            out=canvas_composite_pixel(s,opaque,(CanvasCompositeOperation)op,(uint8_t)next(),true);CHECK((out>>24)==255);
        }
    }
    puts("PASS premultiplied compositing identities, channel bounds, clip endpoints and opaque invariants");return 0;
}
