/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gradient_area_oracle.h"
#include "gradient.h"
#include "background_image.h"
#include "test_memory.h"
#include <math.h>
#include <time.h>
static const CssNumericContext context={.font_size=20,.root_font_size=16,.ex=10,.ch=10,.cap=14,.ic=20,.line_height=24,.root_line_height=20,.viewport_width=800,.viewport_height=480,.percent_basis=1};
static const float current[4]={0,1,0,1};
static CssGradient *gradient(Aster *a,const char *text)
{
    CssSyntax s={0};OK(css_tokenize(a,text,strlen(text),false,&s));CssGradient *g=NULL;
    OK(css_gradient_compute(a,&s,(CssRange){0,(uint32_t)s.count-1},&context,&g));css_syntax_destroy(&s);return g;
}
static void sample(Aster *a,const char *text,double x,double y,uint32_t wanted)
{
    CssGradient *g=gradient(a,text);CssGradientUsed u;OK(css_gradient_resolve(g,200,100,current,&u));uint32_t pixel=css_gradient_sample(&u,x,y);
    if(pixel!=wanted)fprintf(stderr,"%s sample(%g,%g)=%08x wanted=%08x\n",text,x,y,pixel,wanted);
    CHECK(pixel==wanted);css_gradient_used_clear(&u);css_gradient_release(g);
}
static void positions(Aster *a)
{
    const struct {const char *text;double x,y;} cases[]={
        {"left",0,40},{"top",50,0},{"right bottom",100,80},{"bottom right",100,80},
        {"20px 30%",20,24},{"top 10px left",0,10},{"right 10px bottom 25%",90,60},
        {"left calc(20% + 5px) center",25,40},{"center bottom 5px",50,75},{"right -10px top",110,0},
        {"calc(1em + 10%) min(20px, 40%)",30,20}};
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){CssSyntax s={0};OK(css_tokenize(a,cases[i].text,strlen(cases[i].text),false,&s));CssPosition p;
        OK(css_position_parse(a,&s,(CssRange){0,(uint32_t)s.count-1},&context,&p));
        CHECK(fabs(css_position_resolve(&p,0,100)-cases[i].x)<1e-8&&fabs(css_position_resolve(&p,1,80)-cases[i].y)<1e-8);
        HtmlBuffer out={0};OK(css_position_serialize(a,&p,&out));CssSyntax again={0};OK(css_tokenize(a,html_string(&out),out.length,false,&again));CssPosition q;
        OK(css_position_parse(a,&again,(CssRange){0,(uint32_t)again.count-1},&context,&q));
        CHECK(fabs(css_position_resolve(&q,0,100)-cases[i].x)<1e-8&&fabs(css_position_resolve(&q,1,80)-cases[i].y)<1e-8);
        css_position_clear(&q);css_syntax_destroy(&again);html_buffer_free(a,&out);css_position_clear(&p);css_syntax_destroy(&s);
    }
    const char *invalid[]={"","top 10px","10px left","left right","top bottom","center 10px left","left 10px right 20px","left calc(10% + 2px) center center","top 1px 2px","0 0 0"};
    for(size_t i=0;i<sizeof(invalid)/sizeof(*invalid);++i){CssSyntax s={0};OK(css_tokenize(a,invalid[i],strlen(invalid[i]),false,&s));CssPosition p;
        CHECK(css_position_parse(a,&s,(CssRange){0,(uint32_t)s.count-1},&context,&p)==ASTER_INVALID);css_position_clear(&p);css_syntax_destroy(&s);}
}
static void grammar(Aster *a)
{
    const char *valid[]={"linear-gradient(red,blue)","linear-gradient(red)","linear-gradient(0,red,blue)","linear-gradient(to top right,red 10% 30%,blue)",
        "radial-gradient(circle closest-side at right 10px bottom 2em,currentcolor,20%,transparent)","radial-gradient(5em circle at top left,red,blue)",
        "radial-gradient(10% 20px at 10px 20%,red -5px,blue 120%)","radial-gradient(at center,red,blue)",
        "repeating-linear-gradient(-.25turn,red 0,white 0,blue 0)","linear-gradient(red, blue",
        "linear-gradient(rgb(none 255 0),rgb(255 none 255 / none))",
        "linear-gradient(hsl(none 100% 50% / none),blue)","radial-gradient(hwb(none none none),red)",
        "linear-gradient(red,rgb(none 255 none) 30% 70%,blue)",
        "linear-gradient(color(srgb 1 0 0),blue)","linear-gradient(color(srgb none 20% -.25 / none),color(srgb 1.25 0 1 / .5))",
        "linear-gradient(color(srgb 0.000001 0 0),color(srgb 1 1 1))"};
    const char *invalid[]={"linear-gradient()","linear-gradient(red,)","linear-gradient(red, blue, )","linear-gradient(red,,blue)","linear-gradient(10px,red,blue)",
        "linear-gradient(to left right,red,blue)","linear-gradient(to center,red,blue)","linear-gradient(red,20%)","linear-gradient(red,20%,30%,blue)",
        "linear-gradient(red 0 10% 20%,blue)","radial-gradient(circle 20%,red,blue)","radial-gradient(ellipse 10px,red,blue)",
        "radial-gradient(10px 20px circle,red,blue)","radial-gradient(circle circle,red,blue)","radial-gradient(closest-side 10px,red,blue)",
        "radial-gradient(-1px,red,blue)","radial-gradient(at top 10px,red,blue)","radial-gradient(at,red,blue)","linear-gradient(red,blue) junk",
        "linear-gradient(color(srgb),red)","linear-gradient(color(srgb 1 0),red)","linear-gradient(color(srgb 1,0,0),red)",
        "linear-gradient(color(srgb 1 0 0 .5),red)","linear-gradient(color(srgb 1 0 0 /),red)","linear-gradient(color(srgb 1 0 0 / .5 .5),red)",
        "linear-gradient(color(display-p3 1 0 0),red)","linear-gradient(color(srgb 1px 0 0),red)"};
    for(unsigned group=0;group<2;++group){const char *const *list=group?invalid:valid;size_t n=group?sizeof(invalid)/sizeof(*invalid):sizeof(valid)/sizeof(*valid);
        for(size_t i=0;i<n;++i){CssSyntax s={0};OK(css_tokenize(a,list[i],strlen(list[i]),false,&s));bool accepted=css_gradient_valid(&s,(CssRange){0,(uint32_t)s.count-1});
            if(accepted!=(group==0))fprintf(stderr,"gradient grammar %s accepted=%d\n",list[i],accepted);CHECK(accepted==(group==0));css_syntax_destroy(&s);
            if(!group)for(unsigned specified=0;specified<2;++specified){CssGradient *g=gradient(a,list[i]);HtmlBuffer b={0};
                if(specified){CssSyntax source={0};OK(css_tokenize(a,list[i],strlen(list[i]),false,&source));
                    OK(css_gradient_specified(a,&source,(CssRange){0,(uint32_t)source.count-1},&b));css_syntax_destroy(&source);}
                else OK(css_gradient_serialize(g,NULL,&b));CssGradient *copy=gradient(a,html_string(&b));
                CssGradientUsed x,y;OK(css_gradient_resolve(g,200,100,current,&x));OK(css_gradient_resolve(copy,200,100,current,&y));
                for(unsigned py=0;py<100;py+=9)for(unsigned px=0;px<200;px+=11)CHECK(css_gradient_sample(&x,px+.5,py+.5)==css_gradient_sample(&y,px+.5,py+.5));
                css_gradient_used_clear(&x);css_gradient_used_clear(&y);css_gradient_release(copy);css_gradient_release(g);html_buffer_free(a,&b);}
        }
    }
}
static void samples(Aster *a)
{
    sample(a,"linear-gradient(to right,red,blue)",0,50,0xffff0000);sample(a,"linear-gradient(to right,red,blue)",100,50,0xff800080);
    sample(a,"linear-gradient(to right,red,blue)",200,50,0xff0000ff);
    sample(a,"linear-gradient(to bottom right,red,blue)",200,0,0xff800080);sample(a,"linear-gradient(to bottom right,red,blue)",0,100,0xff800080);
    sample(a,"linear-gradient(to right,red,rgba(0,0,255,0))",100,50,0x80800000);
    sample(a,"linear-gradient(to right,red,25%,blue)",50,50,0xff800080);
    sample(a,"linear-gradient(to right,red 80%,lime 20%,blue)",160,50,0xff00ff00);
    sample(a,"linear-gradient(to right,red,blue,white)",100,50,0xff0000ff);
    sample(a,"repeating-linear-gradient(to right,red 10px,blue 30px)",-10,50,0xffff0000);
    sample(a,"repeating-linear-gradient(to right,red 10px,blue 30px)",20,50,0xff800080);
    sample(a,"repeating-linear-gradient(to right,red 0,white 0,blue 0)",0,0,0xffbf80bf);
    sample(a,"radial-gradient(circle 10px at 20px 30px,red,blue)",25,30,0xff800080);
    sample(a,"radial-gradient(10px 20px,red,blue)",100,60,0xff800080);
    sample(a,"radial-gradient(0px 20px,red 0px,blue 20px)",110,50,0xff800080);
    sample(a,"radial-gradient(20px 0px,red,blue)",100,50,0xff0000ff);
    sample(a,"radial-gradient(circle,red -10px,blue 10px)",100,50,0xff800080);
    sample(a,"linear-gradient(currentcolor)",100,50,0xff00ff00);
    sample(a,"radial-gradient(circle 1e-310px,red 0px,blue 20px)",110,50,0xff800080);
    sample(a,"radial-gradient(20px 1e-310px,red 0px,blue 20px)",100,50,0xffff0000);
    sample(a,"radial-gradient(20px 1e-310px,red 0px,blue 20px)",100,51,0xff0000ff);
    sample(a,"repeating-radial-gradient(20px 1e-310px,red 0px,blue 20px)",100,51,0xff800080);
    sample(a,"repeating-radial-gradient(20px 0px,red 0px,5px,blue 20px)",100,50,0xff800080);
}
static void missing_colors(Aster *a,TestMemory *m)
{
    sample(a,"linear-gradient(to right,oklch(97% .032 155deg),oklch(88.9% .07 155deg))",-1,50,0xffe5fcec);
    sample(a,"linear-gradient(to right,oklch(97% .032 155deg),oklch(88.9% .07 155deg))",201,50,0xffb6e9c6);
    sample(a,"linear-gradient(to right,color(srgb 1 0 0),blue)",100,50,0xff8c53a2);
    sample(a,"linear-gradient(color(srgb 2 -.5 0 / 50%))",100,50,0x80800000);
    /* Color4 default Oklab. Golden mixed colors use the independent
     * XYZ/LMS reference matrices; exact missing/end colors need no matrix. */
    sample(a,"linear-gradient(to right,rgb(none 0 0),red)",100,50,0xff630000);
    sample(a,"linear-gradient(to right,rgb(none 0 0),red)",-1,50,0xff000000);
    sample(a,"linear-gradient(to right,rgb(none 0 0),red)",0,50,0xff000000);
    sample(a,"linear-gradient(to right,rgb(none 0 0),rgb(none 0 255))",100,50,0xff000063);
    sample(a,"linear-gradient(to right,red,rgb(none 255 none),blue)",50,50,0xffd0a800);
    sample(a,"linear-gradient(to right,red,rgb(none 255 none),blue)",100,50,0xff00ff00);
    sample(a,"linear-gradient(to right,red,rgb(none 255 none),blue)",150,50,0xff00aabf);
    sample(a,"linear-gradient(to right,rgb(255 0 0 / none),rgb(0 0 255 / .5))",100,50,0x80462a51);
    sample(a,"linear-gradient(to right,rgb(255 0 0 / none),rgb(0 0 255 / none))",100,50,0);
    sample(a,"linear-gradient(to right,hsl(none 100% 50%),blue)",100,50,0xff8c53a2);
    sample(a,"linear-gradient(to right,hsl(none none none),blue)",100,50,0xff0000ff);
    /* HSL L carries individually; H/S carry as an analogous pair. Golden
     * midpoints come from the separate XYZ/LMS reference conversion. */
    sample(a,"linear-gradient(to right,hsl(120 100% none),blue)",100,50,0xff274eab);
    sample(a,"linear-gradient(to right,hsl(none none 50%),blue)",100,50,0xff003bff);
    sample(a,"linear-gradient(to right,blue,hsl(none none 50%))",100,50,0xff003bff);
    sample(a,"linear-gradient(to right,hsl(none none 50% / none),rgb(0 0 255 / .5))",100,50,0x80001e80);
    sample(a,"linear-gradient(to right,hsl(120 100% none),hsl(240 100% none))",100,50,0xff000000);
    sample(a,"linear-gradient(to right,hwb(none none none),hwb(none none none))",100,50,0xff000000);
    sample(a,"linear-gradient(to right,rgb(none none none),rgb(none none none))",100,50,0xff000000);
    sample(a,"linear-gradient(to right,hwb(none none none / none),hwb(none none none / none))",100,50,0);
    sample(a,"linear-gradient(to right,hwb(none none none / none),rgb(0 0 255 / .5))",100,50,0x80000080);
    sample(a,"linear-gradient(to right,rgb(none none none),25%,red)",50,50,0xffff0000);
    sample(a,"linear-gradient(rgb(none none none / none))",100,50,0);
    /* Images3 prescribes endpoint averaging in sRGBA, not the ordinary
     * interpolation space, even for a nonlegacy/zero-period gradient. */
    sample(a,"repeating-linear-gradient(to right,rgb(none 0 0) 0,red 0)",100,50,0xff800000);
    typedef struct {CssLengthValue position;float color[4];bool specified,hint,current_color;} PreviousStop;
    CHECK(sizeof(CssGradientStop)==sizeof(PreviousStop));
    CssGradient *g=gradient(a,"linear-gradient(to right,currentcolor,rgb(none none none / none),blue)"),*plain=gradient(a,"linear-gradient(to right,currentcolor,black,blue)");
    CHECK(!css_gradient_equal(g,plain)&&css_gradient_hash(g)!=css_gradient_hash(plain));
    CssGradientUsed u,v;size_t before=m->bytes;OK(css_gradient_resolve(g,200,100,current,&u));size_t missing_bytes=m->bytes-before;
    before=m->bytes;OK(css_gradient_resolve(plain,200,100,current,&v));size_t plain_bytes=m->bytes-before;
    CHECK(u.pairs&&!v.pairs&&missing_bytes==plain_bytes+2*sizeof(CssGradientUsedPair));
    size_t calls=m->calls,bytes=m->bytes;const float red[4]={1,0,0,1};
    for(unsigned i=0;i<100;++i){const float *c=i%2?red:current;css_gradient_current_color(g,c,&u);
        CHECK(css_gradient_sample(&u,50,50)==(i%2?0xffff0000:0xff00ff00));CHECK(css_gradient_sample(&u,150,50)==0xff0000ff);}
    CHECK(m->calls==calls&&m->bytes==bytes);css_gradient_used_clear(&u);css_gradient_used_clear(&v);css_gradient_release(g);css_gradient_release(plain);
    const struct {const char *source,*expected;} text[]={
        {"linear-gradient(rgb(none 255 0 / none),blue)","linear-gradient(color(srgb none 1 0 / none), rgb(0, 0, 255))"},
        {"linear-gradient(HSLA(480deg NONE 50% / 100%),blue)","linear-gradient(hsl(120 none 50%), rgb(0, 0, 255))"},
        {"linear-gradient(hwb(0.5turn none 30% / .5),blue)","linear-gradient(hwb(180 none 30% / 0.5), rgb(0, 0, 255))"},
        {"linear-gradient(color(srgb 125% -0.5 0 / 2),blue)","linear-gradient(color(srgb 1.25 -0.5 0), rgb(0, 0, 255))"}};
    for(size_t i=0;i<sizeof(text)/sizeof(*text);++i){g=gradient(a,text[i].source);HtmlBuffer b={0};OK(css_gradient_serialize(g,NULL,&b));
        CHECK(!strcmp(html_string(&b),text[i].expected));html_buffer_free(a,&b);css_gradient_release(g);}
    printf("gradient missing components: immutable stop=%zu used stop=%zu optional pair=%zu;100 allocation-free color updates\n",sizeof(CssGradientStop),sizeof(CssGradientUsedStop),sizeof(CssGradientUsedPair));
}
static void failures(Aster *a,TestMemory *m)
{
    const char source[]="radial-gradient(calc(10% + 2px) calc(40% - 3px) at right calc(20% + 1px) bottom 2em, currentColor calc(10% + 1em), 40%, hsl(none none none / none), blue)";
    CssSyntax s={0};OK(css_tokenize(a,source,sizeof(source)-1,false,&s));CssRange r={0,(uint32_t)s.count-1};size_t stable=m->bytes,positions=0;
    for(size_t fail=0;fail<=positions+1;++fail){size_t start=m->calls;m->fail_at=fail?start+fail:0;CssGradient *g=NULL;CssGradientUsed used={0};HtmlBuffer text={0};
        AsterStatus status=css_gradient_compute(a,&s,r,&context,&g);
        if(status==ASTER_OK)status=css_gradient_resolve(g,200,100,current,&used);
        if(status==ASTER_OK)status=css_gradient_serialize(g,current,&text);
        if(status==ASTER_OK){html_buffer_clear(&text);status=css_gradient_specified(a,&s,r,&text);}
        if(!fail)positions=m->calls-start;bool injected=fail&&m->calls>=m->fail_at;m->fail_at=0;
        if(status!=(injected?ASTER_NOMEM:ASTER_OK))fprintf(stderr,"gradient failure %zu/%zu calls=%zu injected=%d status=%d\n",fail,positions,m->calls-start,injected,status);
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));css_gradient_used_clear(&used);css_gradient_release(g);html_buffer_free(a,&text);CHECK(m->bytes==stable);
    }
    css_syntax_destroy(&s);printf("gradient compute/resolve/serialize OOM positions=%zu\n",positions);
}
static void images(Aster *a,TestMemory *m)
{
    const char *valid[]={"none","url(foo.png)","URL('i,co(n).png')","none, url(\"\"), linear-gradient(red,blue), url(../a\\ b.png?x=1#part)","linear-gradient(currentColor,transparent)","url(\"abc\""};
    const char *invalid[]={"","'a.png'","url(a b.png)","none,","none,,url(a)","none url(a)","url(\"a\" extra)","linear-gradient(red,)"};
    for(unsigned group=0;group<2;++group){const char *const *list=group?invalid:valid;size_t n=group?sizeof(invalid)/sizeof(*invalid):sizeof(valid)/sizeof(*valid);
        for(size_t i=0;i<n;++i){CssSyntax s={0};OK(css_tokenize(a,list[i],strlen(list[i]),false,&s));CssRange r={0,(uint32_t)s.count-1};CHECK(css_background_image_valid(&s,r)==!group);
            if(!group){CssBackgroundImages *image=NULL;char base[]="styles/theme.css";
                OK(css_background_image_compute(a,&s,r,&context,(AsterStringView){base,sizeof(base)-1},&image));css_syntax_destroy(&s);base[0]='X';
                bool has_url=false;for(size_t k=0;k<image->count;++k)has_url|=image->items[k].has_url;
                CHECK(!strcmp(html_string(&image->base),has_url?"styles/theme.css":""));
                if(i==3){CHECK(image->count==4&&!image->items[0].has_url&&!image->items[0].gradient);CHECK(image->items[1].has_url&&!image->items[1].url.length);
                    CHECK(image->items[2].gradient);CHECK(!strcmp(html_string(&image->items[3].url),"../a b.png?x=1#part"));}
                css_background_image_retain(image);css_background_image_release(image);HtmlBuffer text={0};OK(css_background_image_serialize(image,NULL,&text));
                CssSyntax copy={0};OK(css_tokenize(a,html_string(&text),text.length,false,&copy));CHECK(css_background_image_valid(&copy,(CssRange){0,(uint32_t)copy.count-1}));
                css_syntax_destroy(&copy);html_buffer_free(a,&text);css_background_image_release(image);
            }else css_syntax_destroy(&s);
        }
    }
    const char text[]="url(\"../one.png\"), radial-gradient(calc(20% + 3px) 20px at right calc(10% + 2px) bottom 3px, currentColor, 20%, blue), none";
    CssSyntax s={0};OK(css_tokenize(a,text,sizeof(text)-1,false,&s));CssRange r={0,(uint32_t)s.count-1};size_t stable=m->bytes,positions=0;
    for(size_t fail=0;fail<=positions+1;++fail){size_t start=m->calls;m->fail_at=fail?start+fail:0;CssBackgroundImages *image=NULL;HtmlBuffer output={0};
        AsterStatus status=css_background_image_compute(a,&s,r,&context,(AsterStringView){"styles/a.css",12},&image);
        if(status==ASTER_OK)status=css_background_image_serialize(image,current,&output);
        if(!fail)positions=m->calls-start;bool injected=fail&&m->calls>=m->fail_at;m->fail_at=0;CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        css_background_image_release(image);html_buffer_free(a,&output);CHECK(m->bytes==stable);}
    css_syntax_destroy(&s);printf("background image values OOM positions=%zu\n",positions);
    HtmlBuffer large={0};for(unsigned i=0;i<257;++i)CHECK(html_buffer_append(a,&large,i?",none":"none",i?5:4));
    OK(css_tokenize(a,html_string(&large),large.length,false,&s));CssBackgroundImages *image=NULL;
    CHECK(css_background_image_compute(a,&s,(CssRange){0,(uint32_t)s.count-1},&context,(AsterStringView){0},&image)==ASTER_LIMIT&&!image);
    css_syntax_destroy(&s);html_buffer_free(a,&large);
}
static void benchmark(Aster *a,TestMemory *m,unsigned rounds)
{
    const char *sources[]={"linear-gradient(to right,red,blue)","linear-gradient(to right,red 120.25px,blue 120.25px)",
        "repeating-linear-gradient(to right,red .25px 2.25px,blue 2.25px 4.25px)","linear-gradient(to right,color(srgb 1 0 0),blue)",
        "radial-gradient(circle,red,blue)","radial-gradient(circle,red 40.25px,blue 40.25px)",
        "repeating-radial-gradient(circle,red .25px 2.25px,blue 2.25px 4.25px)","radial-gradient(circle,color(srgb 1 0 0),blue)"};
    const char *names[]={"smooth-srgb","one-hard-edge","repeated-hard-edges","smooth-oklab",
        "radial-srgb","radial-hard-edge","radial-repeated-hard-edges","radial-oklab"};
    for(unsigned scene=0;scene<sizeof(sources)/sizeof(*sources);++scene){CssGradient *g=gradient(a,sources[scene]);CssGradientUsed u;OK(css_gradient_resolve(g,240,180,current,&u));
        for(unsigned area=0;area<2;++area){size_t calls=m->calls;uint64_t sum=0;clock_t start=clock();
            for(unsigned iteration=0;iteration<rounds;++iteration)for(unsigned y=0;y<180;++y)for(unsigned x=0;x<240;++x){
                CssGradientFootprint f={x+.5,y+.5,1,0,0,1,240,180};sum+=area?css_gradient_sample_pixel(&u,&f):css_gradient_sample(&u,f.x,f.y);}
            double seconds=(double)(clock()-start)/CLOCKS_PER_SEC;CHECK(m->calls==calls);
            printf("{\"scene\":\"%s\",\"mode\":\"%s\",\"samples\":%llu,\"cpu_seconds\":%.9f,\"checksum\":%llu,\"allocations\":0}\n",names[scene],area?"pixel":"point",(unsigned long long)rounds*240*180,seconds,(unsigned long long)sum);}
        css_gradient_used_clear(&u);css_gradient_release(g);}
}
static uint32_t image_sample(const CssGradientUsed *u,unsigned x,unsigned y,unsigned w,unsigned h,unsigned mode)
{
    if(mode==1)return css_gradient_sample(u,x+.5,y+.5);
    if(mode==2){CssGradientFootprint f={x+.5,y+.5,1,0,0,1,w,h};return css_gradient_sample_pixel(u,&f);}
    /* Independent uniform pixel-area oracle. It calls the point color law,
     * never the production footprint/clip/adaptive integration routines. */
    uint64_t sum[4]={0};for(unsigned j=0;j<64;++j)for(unsigned i=0;i<64;++i){
        uint32_t p=css_gradient_sample(u,x+(i+.5)/64,y+(j+.5)/64);
        for(unsigned k=0;k<4;++k)sum[k]+=(p>>(8*k))&255;}
    uint32_t p=0;for(unsigned k=0;k<4;++k)p|=(uint32_t)((sum[k]+2048)/4096)<<(8*k);return p;
}
int main(int argc,char **argv)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=m.bytes;
    unsigned image_mode=argc==6?(!strcmp(argv[1],"--image")?1:!strcmp(argv[1],"--pixel-image")?2:!strcmp(argv[1],"--area-reference-image")?3:0):0;
    if(image_mode){
        unsigned w=(unsigned)strtoul(argv[3],NULL,10),h=(unsigned)strtoul(argv[4],NULL,10);CHECK(w&&h&&w<=4096&&h<=4096);
        CssGradient *g=gradient(a,argv[2]);CssGradientUsed u;OK(css_gradient_resolve(g,w,h,current,&u));FILE *f=fopen(argv[5],"wb");CHECK(f);
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){uint32_t p=image_sample(&u,x,y,w,h,image_mode);
            CHECK(fwrite(&p,4,1,f)==1);}CHECK(!fclose(f));css_gradient_used_clear(&u);css_gradient_release(g);
    }else if(argc==3&&!strcmp(argv[1],"--benchmark")){unsigned rounds=(unsigned)strtoul(argv[2],NULL,10);CHECK(rounds&&rounds<=1000);benchmark(a,&m,rounds);}
    else{CHECK(argc==1);positions(a);grammar(a);samples(a);missing_colors(a,&m);failures(a,&m);images(a,&m);}
    CHECK(m.bytes==base);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);puts("PASS CSS positions and gradient grammar/geometry/fixup/alpha/repetition/serialization/cleanup");return 0;
}
