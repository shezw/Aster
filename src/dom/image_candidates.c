/* Aster | HTML srcset descriptor parsing and density selection | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "image_candidates.h"
#include "number.h"
#include <math.h>

typedef struct {
    double width, density;
    bool has_width, has_density, has_height, invalid;
} Descriptors;

static bool space(char c)
{
    return html_space((unsigned char)c);
}

static bool positive_integer(AsterStringView value,double *result)
{
    double n=0;
    for(size_t i=0;i<value.length;++i){
        char c=value.data[i];
        if(c<'0' || c>'9')return false;
        n=n*10+(c-'0');
    }
    *result=n;
    return n>0;
}

static AsterStatus descriptor(Aster *a,AsterStringView value,Descriptors *d)
{
    char suffix=value.data[--value.length];
    double n;
    if(suffix=='x' && !d->has_density && !d->has_width && !d->has_height){
        bool valid=false;
        AsterStatus st=dom_number_parse(a,value,true,&n,&valid);
        if(st!=ASTER_OK)return st;
        if(valid && n>=0){d->density=n;d->has_density=true;return ASTER_OK;}
    }else if(suffix=='w' && !d->has_width && !d->has_density && positive_integer(value,&n)){
        d->width=n;d->has_width=true;return ASTER_OK;
    }else if(suffix=='h' && !d->has_height && !d->has_density && positive_integer(value,&n)){
        d->has_height=true;return ASTER_OK;
    }
    d->invalid=true;
    return ASTER_OK;
}

static void consider(DomImageCandidate *best,AsterStringView url,double density,double ratio)
{
    if(!best->url.length || (best->density<ratio && density>best->density) ||
       (density>=ratio && density<best->density))
        *best=(DomImageCandidate){url,density};
}

AsterStatus dom_image_candidates(Aster *a,AsterStringView set,AsterStringView fallback,
                                 double source_size,double ratio,DomImageCandidate *best)
{
    *best=(DomImageCandidate){0};
    bool has_width=false,has_one=false;
    size_t pos=0;
    while(pos<set.length){
        while(pos<set.length && (space(set.data[pos]) || set.data[pos]==','))++pos;
        size_t start=pos;
        while(pos<set.length && !space(set.data[pos]))++pos;
        if(pos==start)break;
        AsterStringView url={set.data+start,pos-start};
        Descriptors d={.density=1};
        if(url.data[url.length-1]==','){
            do{--url.length;}while(url.length && url.data[url.length-1]==',');
        }else{
            while(pos<set.length){
                while(pos<set.length && space(set.data[pos]))++pos;
                if(pos==set.length)break;
                if(set.data[pos]==','){++pos;break;}
                size_t token=pos;
                bool in_parens=false;
                while(pos<set.length){
                    char c=set.data[pos];
                    if(!in_parens && (space(c) || c==','))break;
                    if(c=='(')in_parens=true;
                    if(c==')')in_parens=false;
                    ++pos;
                }
                AsterStatus st=descriptor(a,(AsterStringView){set.data+token,pos-token},&d);
                if(st!=ASTER_OK)return st;
            }
        }
        if(d.invalid || (d.has_height && !d.has_width) || !url.length)continue;
        double density=d.has_width?(source_size>0?d.width/source_size:INFINITY):d.density;
        has_width|=d.has_width;
        has_one|=density==1;
        consider(best,url,density,ratio);
    }
    if(fallback.length && !has_width && !has_one)consider(best,fallback,1,ratio);
    return ASTER_OK;
}
