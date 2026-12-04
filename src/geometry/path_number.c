/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "path_data.h"
#include <float.h>
#include <math.h>
static bool digit(char c){return c>='0' && c<='9';}
void aster_path_space(AsterPathScan *s)
{
    while(s->at<s->length){char c=s->data[s->at];
        if(c!=' ' && c!='\t' && c!='\r' && c!='\n')break;++s->at;}
}
bool aster_path_separator(AsterPathScan *s,bool comma)
{
    aster_path_space(s);
    if(comma && s->at<s->length && s->data[s->at]==','){++s->at;aster_path_space(s);}
    return s->at<s->length;
}
bool aster_path_number(AsterPathScan *s,double *out)
{
    size_t begin=s->at;bool negative=false;
    if(s->at<s->length && (s->data[s->at]=='+' || s->data[s->at]=='-'))negative=s->data[s->at++]=='-';
    double mantissa=0;size_t digits=0,kept=0,omitted=0,fraction=0;bool significant=false;
    for(unsigned part=0;part<2;++part){
        while(s->at<s->length && digit(s->data[s->at])){
            unsigned n=(unsigned)(s->data[s->at++]-'0');++digits;if(part)++fraction;
            significant|=n!=0;
            if(significant){if(kept<17){mantissa=mantissa*10+n;++kept;}else ++omitted;}
        }
        if(part || s->at==s->length || s->data[s->at]!='.')break;++s->at;
    }
    if(!digits){s->at=begin;return false;}
    int exponent=0;bool minus=false;
    if(s->at<s->length && (s->data[s->at]=='e' || s->data[s->at]=='E')){
        ++s->at;
        if(s->at<s->length && (s->data[s->at]=='+' || s->data[s->at]=='-'))minus=s->data[s->at++]=='-';
        size_t start=s->at;
        while(s->at<s->length && digit(s->data[s->at])){
            /* Attribute length is bounded; exponent saturation avoids overflow
             * even for adversarial million-digit exponents. */
            if(exponent<10000000)exponent=exponent*10+s->data[s->at]-'0';++s->at;
        }
        if(start==s->at){s->at=begin;return false;}
    }
    double power=(minus?-(double)exponent:exponent)+(double)omitted-(double)fraction;
    double value=!mantissa || power< -340 ? 0 : power>309 ? INFINITY : mantissa*pow(10,power);
    if(!isfinite(value) || value>FLT_MAX){s->at=begin;return false;}
    *out=negative?-value:value;return true;
}
