/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "filter.h"
#include "gfx_internal.h"
#include "internal.h"
#include <limits.h>
#include <math.h>

AsterStatus aster_filter_halo(const AsterFilterOp *ops,size_t count,unsigned *halo)
{
    if (!halo || (count && !ops)) return ASTER_INVALID;
    unsigned result=0;
    for (size_t i=0;i<count;++i) {
        AsterFilterOp op=ops[i];
        if (op.kind<ASTER_FILTER_BLUR || op.kind>ASTER_FILTER_SEPIA || !isfinite(op.amount) ||
            (op.amount<0 && op.kind!=ASTER_FILTER_HUE_ROTATE)) return ASTER_INVALID;
        if (op.kind==ASTER_FILTER_BLUR) {
            AsterBlurPlan plan;
            AsterStatus status=aster_blur_plan(op.amount,&plan);
            if (status!=ASTER_OK) return status;
            if (plan.support>UINT_MAX-result) return ASTER_LIMIT;
            result+=plan.support;
        }
    }
    *halo=result;
    return ASTER_OK;
}

typedef struct { double m[3][3],bias; } ColorMatrix;

static ColorMatrix color_matrix(AsterFilterOp op)
{
    ColorMatrix color={.m={{1,0,0},{0,1,0},{0,0,1}}};
    double v=op.amount;
    switch (op.kind) {
    case ASTER_FILTER_BRIGHTNESS:
    case ASTER_FILTER_CONTRAST:
    case ASTER_FILTER_INVERT:
        if (op.kind==ASTER_FILTER_INVERT) {
            color.bias=fmin(1,v);v=1-2*color.bias;
        } else if (op.kind==ASTER_FILTER_CONTRAST) color.bias=(1-v)/2;
        for (unsigned i=0;i<3;++i) color.m[i][i]=v;
        break;
    case ASTER_FILTER_SEPIA: {
        const double sepia[3][3]={{.393,.769,.189},{.349,.686,.168},{.272,.534,.131}};
        v=fmin(1,v);
        for (unsigned i=0;i<3;++i) for (unsigned j=0;j<3;++j)
            color.m[i][j]+=(sepia[i][j]-color.m[i][j])*v;
        break;
    }
    case ASTER_FILTER_GRAYSCALE:
    case ASTER_FILTER_SATURATE: {
        const double gray[3]={.2126,.7152,.0722},sat[3]={.213,.715,.072};
        const double *weights=op.kind==ASTER_FILTER_GRAYSCALE?gray:sat;
        double saturation=op.kind==ASTER_FILTER_GRAYSCALE?1-fmin(1,v):v;
        for (unsigned i=0;i<3;++i) for (unsigned j=0;j<3;++j)
            color.m[i][j]=weights[j]*(1-saturation)+(i==j?saturation:0);
        break;
    }
    case ASTER_FILTER_HUE_ROTATE: {
        double angle=remainder(v,360)*0.017453292519943295;
        double c=cos(angle),s=sin(angle);
        const double base[3]={.213,.715,.072};
        const double sine[3][3]={{-.213,-.715,.928},{.143,.140,-.283},{-.787,.715,.072}};
        for (unsigned i=0;i<3;++i) for (unsigned j=0;j<3;++j)
            color.m[i][j]=base[j]+((i==j)-base[j])*c+sine[i][j]*s;
        break;
    }
    default: break;
    }
    return color;
}

void aster_eigen_transfer(uint32_t *,size_t,const double [4][4]);

bool aster_filter_op_matrix(AsterFilterOp op, float out[20])
{
    if (!out) return false;
    memset(out, 0, sizeof(float) * 20u);
    if (op.kind == ASTER_FILTER_OPACITY) {
        float a = (float)fmax(0.0, fmin(1.0, op.amount));
        out[0] = 1.0f; out[6] = 1.0f; out[12] = 1.0f; out[18] = a;
        return true;
    }
    if (op.kind < ASTER_FILTER_BRIGHTNESS || op.kind > ASTER_FILTER_SEPIA)
        return false;
    ColorMatrix cm = color_matrix(op);
    for (unsigned r = 0; r < 3u; ++r) {
        out[r * 5u + 0u] = (float)cm.m[r][0];
        out[r * 5u + 1u] = (float)cm.m[r][1];
        out[r * 5u + 2u] = (float)cm.m[r][2];
        out[r * 5u + 3u] = 0.0f;
        out[r * 5u + 4u] = (float)cm.bias;
    }
    out[18] = 1.0f; /* Preserve alpha */
    return true;
}

static void transfer(uint32_t *pixels,size_t count,AsterFilterOp op)
{
    double coefficients[4][4]={{0}};
    if(op.kind==ASTER_FILTER_OPACITY){
        for(unsigned i=0;i<4;++i)coefficients[i][i]=fmin(1,op.amount);
    }else{
        ColorMatrix matrix=color_matrix(op);
        coefficients[0][0]=1;
        for(unsigned i=0;i<3;++i){
            coefficients[i+1][0]=matrix.bias;
            for(unsigned j=0;j<3;++j)coefficients[i+1][j+1]=matrix.m[i][j];
        }
    }
    aster_eigen_transfer(pixels,count,(const double (*)[4])coefficients);
}

AsterStatus aster_filter_pixels(Aster *owner,const AsterFilterOp *ops,size_t count,uint32_t *pixels,
    uint32_t *scratch,uint32_t width,uint32_t height)
{
    if (!pixels || !width || !height || (size_t)width>SIZE_MAX/height/4) return ASTER_INVALID;
    unsigned halo;
    AsterStatus status=aster_filter_halo(ops,count,&halo);
    if (status!=ASTER_OK) return status;
    if (halo && (!scratch || scratch==pixels)) return ASTER_INVALID;
    for (size_t i=0;i<count;++i) {
        if (ops[i].kind==ASTER_FILTER_BLUR) {
            if (!ops[i].amount) continue;
            AsterBlurPlan plan;
            status=aster_blur_plan(ops[i].amount,&plan);
            if (status==ASTER_OK) status=aster_backend_blur(owner,&plan,(uint8_t *)pixels,(uint8_t *)scratch,width,height,4);
            if (status!=ASTER_OK) return status;
        } else transfer(pixels,(size_t)width*height,ops[i]);
    }
    return ASTER_OK;
}
