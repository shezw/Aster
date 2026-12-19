/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../canvas/gradient.h"
#include "../css/values.h"
#include <math.h>
static JSClassID gradient_class;
static void finalized(JSRuntime *runtime,JSValue value)
{(void)runtime;canvas_gradient_release(JS_GetOpaque(value,gradient_class));}
CanvasGradient *script_canvas_gradient(JSValueConst value)
{return JS_GetOpaque(value,gradient_class);}
static int hex_digit(unsigned char c)
{
    if(c>='0' && c<='9')return c-'0';
    if(c>='a' && c<='f')return c-'a'+10;
    if(c>='A' && c<='F')return c-'A'+10;
    return -1;
}
static bool ascii_space(unsigned char c)
{return c==' ' || c=='\t' || c=='\n' || c=='\f' || c=='\r';}
static bool parse_plain_number(const char *s,size_t len,size_t *pos,double *out)
{
    size_t i=*pos;
    while(i<len && ascii_space((unsigned char)s[i]))++i;
    bool neg=false;
    if(i<len && (s[i]=='-' || s[i]=='+')){neg=(s[i]=='-');++i;}
    size_t start=i;
    double val=0;
    bool has_digits=false;
    while(i<len && s[i]>='0' && s[i]<='9'){val=val*10.0+(s[i]-'0');has_digits=true;++i;}
    if(i<len && s[i]=='.'){
        ++i;
        double scale=0.1;
        while(i<len && s[i]>='0' && s[i]<='9'){val+=(s[i]-'0')*scale;scale*=0.1;has_digits=true;++i;}
    }
    if(!has_digits || i==start)return false;
    if(i<len && (s[i]=='e' || s[i]=='E' || s[i]=='%'))return false;
    while(i<len && ascii_space((unsigned char)s[i]))++i;
    *pos=i;
    *out=neg?-val:val;
    return true;
}
static bool fast_parse_canvas_color(const char *text,size_t length,CanvasColor *out)
{
    size_t i=0,j=length;
    while(i<j && ascii_space((unsigned char)text[i]))++i;
    while(j>i && ascii_space((unsigned char)text[j-1]))--j;
    size_t n=j-i;
    const char *s=text+i;
    if(n>=4 && s[0]=='#'){
        if(n==4 || n==5){
            int r=hex_digit((unsigned char)s[1]),g=hex_digit((unsigned char)s[2]),b=hex_digit((unsigned char)s[3]);
            int a=n==5?hex_digit((unsigned char)s[4]):15;
            if(r<0 || g<0 || b<0 || a<0)return false;
            *out=(CanvasColor){r*17.0,g*17.0,b*17.0,a*17.0};
            return true;
        }
        if(n==7 || n==9){
            int h[8];
            size_t count=n-1;
            for(size_t k=0;k<count;++k){h[k]=hex_digit((unsigned char)s[1+k]);if(h[k]<0)return false;}
            double a=count==8?(h[6]*16+h[7]):255.0;
            *out=(CanvasColor){(double)(h[0]*16+h[1]),(double)(h[2]*16+h[3]),(double)(h[4]*16+h[5]),a};
            return true;
        }
        return false;
    }
    if(n>=10 && s[n-1]==')' &&
       (s[0]=='r' || s[0]=='R') && (s[1]=='g' || s[1]=='G') && (s[2]=='b' || s[2]=='B')){
        size_t pos=3;
        if(s[pos]=='a' || s[pos]=='A')++pos;
        if(pos>=n || s[pos]!='(')return false;
        ++pos;
        double c[4]={0,0,0,1.0};
        if(!parse_plain_number(s,n-1,&pos,&c[0]) || pos>=n-1 || s[pos]!=',')return false;
        ++pos;
        if(!parse_plain_number(s,n-1,&pos,&c[1]) || pos>=n-1 || s[pos]!=',')return false;
        ++pos;
        if(!parse_plain_number(s,n-1,&pos,&c[2]))return false;
        if(pos<n-1){
            if(s[pos]!=',')return false;
            ++pos;
            if(!parse_plain_number(s,n-1,&pos,&c[3]))return false;
        }
        if(pos!=n-1)return false;
        for(unsigned k=0;k<3;++k){if(c[k]<0)c[k]=0;else if(c[k]>255)c[k]=255;}
        if(c[3]<0)c[3]=0;else if(c[3]>1)c[3]=1;
        *out=(CanvasColor){c[0],c[1],c[2],c[3]*255.0};
        return true;
    }
    return false;
}
AsterStatus script_canvas_color_str(Aster *owner,const char *text,size_t length,CanvasColor *out,bool *valid)
{
    if(fast_parse_canvas_color(text,length,out)){*valid=true;return ASTER_OK;}
    *valid=false;
    CssSyntax syntax;AsterStatus status=css_tokenize(owner,text,length,false,&syntax);
    CssColor c;*valid=status==ASTER_OK && css_color(&syntax,(CssRange){0,(uint32_t)syntax.count-1},&c);css_syntax_destroy(&syntax);
    if(*valid){float rgba[4],current[]={0,0,0,1};css_color_rgba(&c,current,rgba);*out=(CanvasColor){rgba[0]*255.,rgba[1]*255.,rgba[2]*255.,rgba[3]*255.};}
    return status;
}
AsterStatus script_canvas_color(JSContext *ctx,JSValueConst value,CanvasColor *out,bool *valid)
{
    *valid=false;size_t length;const char *text=JS_ToCStringLen(ctx,&length,value);if(!text)return ASTER_NOMEM;
    AsterStatus status=script_canvas_color_str(script_context(ctx)->owner,text,length,out,valid);
    JS_FreeCString(ctx,text);
    return status;
}
static JSValue access(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    (void)self;int32_t op;if(!argc || JS_ToInt32(ctx,&op,argv[0])<0)return JS_EXCEPTION;
    if(op==0 || op==1){
        unsigned count=op?6:4;double values[6];if(argc<(int)count+1)return JS_ThrowTypeError(ctx,"Gradient coordinates required");
        for(unsigned i=0;i<count;++i){if(JS_ToFloat64(ctx,&values[i],argv[i+1])<0)return JS_EXCEPTION;if(!isfinite(values[i]))return JS_ThrowTypeError(ctx,"Non-finite gradient coordinate");}
        if(op && (values[2]<0 || values[5]<0))return script_dom_error(ctx,"IndexSizeError","Negative gradient radius");
        CanvasGradient *g;AsterStatus status=canvas_gradient_create(script_context(ctx)->owner,op!=0,values,&g);if(status!=ASTER_OK)return script_status(ctx,status);
        JSValue result=JS_NewObjectClass(ctx,gradient_class);if(JS_IsException(result)){canvas_gradient_release(g);return result;}
        JS_SetOpaque(result,g);return result;
    }
    if(op!=2 || argc<4)return JS_ThrowTypeError(ctx,"Gradient stop required");
    CanvasGradient *g=JS_GetOpaque2(ctx,argv[1],gradient_class);if(!g)return JS_EXCEPTION;
    double offset;if(JS_ToFloat64(ctx,&offset,argv[2])<0)return JS_EXCEPTION;
    if(!isfinite(offset))return JS_ThrowTypeError(ctx,"Non-finite gradient offset");
    if(offset<0 || offset>1)return script_dom_error(ctx,"IndexSizeError","Gradient offset outside 0..1");
    CanvasColor color;bool valid;AsterStatus status=script_canvas_color(ctx,argv[3],&color,&valid);if(status!=ASTER_OK)return script_status(ctx,status);
    if(!valid)return script_dom_error(ctx,"SyntaxError","Invalid gradient color");
    AsterColor rounded={(uint8_t)(color.r+.5),(uint8_t)(color.g+.5),(uint8_t)(color.b+.5),(uint8_t)(color.a+.5)};
    return script_status(ctx,canvas_gradient_stop(g,offset,rounded));
}
JSValue script_canvas_gradients_init(AsterScript *s)
{
    JS_NewClassID(&gradient_class);JSClassDef cls={.class_name="AsterCanvasGradient",.finalizer=finalized};
    if(script_ensure_class(s->runtime,gradient_class,&cls)<0)return JS_EXCEPTION;
    return JS_NewCFunction(s->context,access,"gradientAccess",1);
}
