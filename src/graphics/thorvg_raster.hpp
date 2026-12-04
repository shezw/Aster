/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Included by the pinned software rasterizer after its compositing helpers.
 * No ThorVG type crosses the public Aster API. No surface-sized allocation or
 * color table is needed: one fixed span buffer is reused for covered pixels. */
struct AsterTvgRasterModeError {};
bool asterRasterShape(SwSurface* surface, SwShape* shape, const RenderRegion& bbox,
    const AsterRasterSource* source, const Matrix& transform, uint8_t opacity)
{
    double a=transform.e11,b=transform.e21,c=transform.e12,d=transform.e22,e=transform.e13,f=transform.e23;
    double det=a*d-b*c;
    if(!std::isfinite(det) || det==0)return true;
    double dx=d/det,dy=-b/det,ex=-c/det,ey=a/det,ox=(c*f-d*e)/det,oy=(b*e-a*f)/det;
    bool matted=_compositing(surface) && _matting(surface);
    // Aster only exposes alpha masking; fail explicitly for an unconnected
    // vendor compositing mode instead of silently dropping source pixels.
    if(_compositing(surface) && !matted)throw AsterTvgRasterModeError{};
    if(surface->channelSize!=1 && surface->channelSize!=4)throw AsterTvgRasterModeError{};
    uint32_t pixels[256];
    auto row=[&](int x,int y,int len,uint8_t coverage){
        uint8_t amount=MULTIPLY(coverage,opacity);
        if(!amount)return;
        for(int offset=0;offset<len;offset+=256){
            uint32_t count=std::min(256,len-offset);double px=x+offset+.5,py=y+.5;
            AsterRasterSpan span{dx*px+ex*py+ox,dy*px+ey*py+oy,dx,dy,ex,ey,count};
            auto status=source->sample(source->context,&span,pixels);
            if(status!=ASTER_OK)throw AsterTvgRasterError{status};
            // Borrow a one-row image. The renderer selects its native row
            // blend, matte and target-format implementation for this span.
            const int left=x+offset;
            SwImage image{};
            image.buf32=pixels;image.w=count;image.h=1;image.stride=count;
            image.ox=-left;image.oy=-y;image.channelSize=4;image.direct=true;
            RenderRegion region{{left,y},{left+static_cast<int>(count),y+1}};
            if(surface->channelSize==1 && !matted && amount<255){
                // ThorVG's direct A8 partial-opacity mode interpolates the
                // destination. Apply coverage to the source on a clear row
                // first, then let its full-opacity A8 OVER consume it.
                uint32_t covered[256]={};
                rasterTranslucentPixel32(covered,pixels,count,amount);
                image.buf32=covered;
                if(!rasterDirectImage(surface,image,region,255))throw AsterTvgRasterModeError{};
            }else{
                if(matted && _blending(surface) && surface->channelSize==4)
                    std::transform(pixels,pixels+count,pixels,[](uint32_t v){return rasterUnpremultiply(v);});
                if(!rasterDirectImage(surface,image,region,amount))throw AsterTvgRasterModeError{};
            }
        }
    };
    if(shape->fastTrack){for(int y=bbox.min.y;y<bbox.max.y;++y)row(bbox.min.x,y,bbox.w(),255);}
    else for(const auto& span:AsterSwSpans{shape->rle,bbox})row(span.x,span.y,span.len,span.coverage);
    return true;
}
