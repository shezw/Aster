/* Aster | Roman software backend. Coordinates are device pixels throughout.
 * Preflight the entire retained tree before clearing or touching the target. */
#include "gfx_internal.h"
#include "roman.h"
#include <float.h>
#include <string.h>
#include <math.h>

typedef struct Mask {
    RomanShape shape;
    RomanPath *path;
    bool even_odd;
    const struct Mask *next;
} Mask;
typedef struct {
    RomanWindow clip;
    const Mask *mask;
    float sx, sy, x, y;
    unsigned alpha;
    float b, c;
    RomanTarget behind;
    int bx, by;
    int ox, oy; /* absolute origin of the current target */

} State;

static uint32_t argb(AsterColor c, unsigned alpha)
{
    return ((c.a*alpha+127)/255 << 24) | ((uint32_t)c.r<<16) | ((uint32_t)c.g<<8) | c.b;
}

static bool near_control(float got, float start, float end)
{
    float want=start+(end-start)*0.55228475f;
    return fabsf(got-want)<=4*FLT_EPSILON*fmaxf(1,fmaxf(fabsf(start),fabsf(end)));
}

/* Validate all four control pairs too. A cubic with matching endpoints
 * alone may be a bevel, a concave corner, or an arbitrary SVG segment. */
static bool read_box(const AsterPath *path, State s, RomanShape *box)
{
    const AsterPathCommand *p=path->commands;
    float l,t,r,b;
    *box=(RomanShape){0};
    if(path->count==5 && p[0].op==ASTER_MOVE && p[1].op==ASTER_LINE &&
       p[2].op==ASTER_LINE && p[3].op==ASTER_LINE && p[4].op==ASTER_CLOSE){
        l=p[0].p[0]; t=p[0].p[1]; r=p[2].p[0]; b=p[2].p[1];
        if(!((p[1].p[0]==r && p[1].p[1]==t && p[3].p[0]==l && p[3].p[1]==b) ||
             (p[1].p[0]==l && p[1].p[1]==b && p[3].p[0]==r && p[3].p[1]==t)))return false;
        if(l>r){float v=l;l=r;r=v;}
        if(t>b){float v=t;t=b;b=v;}
    }else if(path->count==10 && p[0].op==ASTER_MOVE && p[9].op==ASTER_CLOSE){
        for(unsigned i=1;i<9;i+=2){
            if(p[i].op!=ASTER_LINE || p[i+1].op!=ASTER_CUBIC)return false;
            const float *a=p[i].p,*c=p[i+1].p;
            unsigned u=(i>>1)&1, v=1-u;
            if(c[v]!=a[v] || c[2+u]!=c[4+u] ||
               !near_control(c[u],a[u],c[4+u]) || !near_control(c[2+v],c[4+v],a[v]))return false;
        }
        l=p[6].p[4]; t=p[0].p[1]; r=p[2].p[4]; b=p[4].p[5];
        if(p[1].p[1]!=t || p[3].p[0]!=r || p[5].p[1]!=b || p[7].p[0]!=l ||
           p[8].p[4]!=p[0].p[0] || p[8].p[5]!=t || l>r || t>b)return false;
        float rx[]={p[0].p[0]-l,r-p[1].p[0],r-p[4].p[4],p[5].p[0]-l};
        float ry[]={p[7].p[1]-t,p[2].p[5]-t,b-p[3].p[1],b-p[6].p[5]};
        if(p[0].p[0]>p[1].p[0] || p[2].p[5]>p[3].p[1] ||
           p[4].p[4]<p[5].p[0] || p[6].p[5]<p[7].p[1])return false;
        for(unsigned i=0;i<4;i++){
            box->rx[i]=rx[i]*s.sx; box->ry[i]=ry[i]*s.sy;
            if(!(box->rx[i]>=0 && box->rx[i]<=2048 && box->ry[i]>=0 && box->ry[i]<=2048))return false;
        }
    }else return false;
    l=l*s.sx+s.x; r=r*s.sx+s.x; t=t*s.sy+s.y; b=b*s.sy+s.y;
    box->bounds=(RomanWindow){l,t,r,b};
    return fabsf(l)<=1048576 && fabsf(t)<=1048576 && r-l<=1048576 && b-t<=1048576;
}

static RomanWindow intersect(RomanWindow a,RomanWindow b)
{
    return (RomanWindow){fmaxf(a.left,b.left), fmaxf(a.top,b.top),
                         fminf(a.right,b.right), fminf(a.bottom,b.bottom)};
}

static bool empty(RomanWindow w)
{ return w.left>=w.right || w.top>=w.bottom; }

typedef struct {
    RomanShape shape;
    const RomanShape *hole;
    uint32_t color;
    RomanTarget source;
    bool nearest;
    const RomanVertex *line;
    size_t count;
    float width;
    RomanPath *path;
    RomanBrush brush;
    bool even_odd, flat, gradient_box;
} Paint;

static RomanShape local(RomanShape a,int x,int y)
{
    a.bounds.left-=x; a.bounds.right-=x; a.bounds.top-=y; a.bounds.bottom-=y;
    return a;
}

static void draw(RomanTarget d,State s,const Paint *p,int x,int y)
{
    RomanShape a=local(p->shape,x,y), b;
    RomanWindow c={s.clip.left-x,s.clip.top-y,s.clip.right-x,s.clip.bottom-y};
    if(p->gradient_box)roman_gradient_box(d,c,&a,p->path,x,y,p->brush);
    else if(p->path)roman_draw_path(d,c,p->path,x,y,p->brush,p->even_odd,p->width,p->flat);
    else if(p->line)roman_draw_line(d,c,p->line,p->count,x,y,p->width,p->color);
    else if(p->source.pixels)roman_draw_image(d,c,p->source,a.bounds,s.alpha,p->nearest);
    else{
        if(p->hole)b=local(*p->hole,x,y);
        roman_fill_box(d,c,&a,p->hole?&b:NULL,p->color);
    }
}

/* Full containment lets leaves bypass the two short mask rows. */
static bool contains(const RomanShape *shape,RomanWindow w)
{
    RomanWindow a=shape->bounds;
    if(w.left<a.left || w.top<a.top || w.right>a.right || w.bottom>a.bottom)return false;
    for(unsigned i=0;i<4;i++){
        float dx=i==0 || i==3?w.left-a.left:a.right-w.right;
        float dy=i<2?w.top-a.top:a.bottom-w.bottom;
        if(dx<shape->rx[i] && dy<shape->ry[i])return false;
    }
    return true;
}

static void masked(RomanTarget d,State s,const Paint *p,RomanWindow w)
{
    enum { WIDTH=128 };
    uint32_t pixels[WIDTH], alpha[WIDTH];
    RomanWindow sb=p->shape.bounds;
    bool direct_img=p->source.pixels && !p->path && !p->line && !p->gradient_box &&
                    sb.left==(int)sb.left && sb.top==(int)sb.top &&
                    sb.right-sb.left==p->source.width && sb.bottom-sb.top==p->source.height &&
                    s.clip.left<=w.left && s.clip.right>=w.right &&
                    s.clip.top<=w.top && s.clip.bottom>=w.bottom;
    int ix=(int)sb.left, iy=(int)sb.top;
    for(int y=w.top;y<w.bottom;y++){
        RomanWindow full_row={w.left,y,w.right,y+1};
        const Mask *row_edge=s.mask;
        while(row_edge && !row_edge->path && contains(&row_edge->shape,full_row))row_edge=row_edge->next;
        if(!row_edge){
            State band=s;
            band.clip=intersect(s.clip,full_row);
            draw(d,band,p,s.ox,s.oy);
            continue;
        }
        for(int x=w.left;x<w.right;x+=WIDTH){
            int count=(int)w.right-x;
            if(count>WIDTH)count=WIDTH;
            RomanWindow tile={x,y,x+count,y+1};
            const Mask *edge=row_edge;
            while(edge && !edge->path && contains(&edge->shape,tile))edge=edge->next;
            if(!edge){
                State band=s;
                band.clip=intersect(s.clip,tile);
                draw(d,band,p,s.ox,s.oy);
                continue;
            }
            RomanTarget coverage={alpha,count,1,WIDTH};
            if(direct_img && !edge->next && x>=ix && x+count<=ix+p->source.width &&
               y>=iy && y<iy+p->source.height){
                RomanShape a=local(edge->shape,x,y);
                roman_clear_rect(coverage,0,0,count,1,0);
                if(edge->path)roman_draw_path(coverage,(RomanWindow){0,0,count,1},edge->path,x,y,
                    (RomanBrush){.color=0xffffffffu},edge->even_odd,0,false);
                else roman_fill_box(coverage,(RomanWindow){0,0,count,1},&a,NULL,0xffffffffu);
                roman_layer_row(d.pixels+(size_t)(y-s.oy)*d.stride+(x-s.ox),
                                p->source.pixels+(size_t)(y-iy)*p->source.stride+(x-ix),
                                alpha,count,s.alpha,ROMAN_OVER);
                continue;
            }
            RomanTarget line={pixels,count,1,WIDTH};
            roman_clear_rect(line,0,0,count,1,0);
            draw(line,s,p,x,y);
            if(!edge->next){
                RomanShape a=local(edge->shape,x,y);
                roman_clear_rect(coverage,0,0,count,1,0);
                if(edge->path)roman_draw_path(coverage,(RomanWindow){0,0,count,1},edge->path,x,y,
                    (RomanBrush){.color=0xffffffffu},edge->even_odd,0,false);
                else roman_fill_box(coverage,(RomanWindow){0,0,count,1},&a,NULL,0xffffffffu);
                roman_layer_row(d.pixels+(size_t)(y-s.oy)*d.stride+(x-s.ox),pixels,alpha,count,255,ROMAN_OVER);
                continue;
            }
            for(const Mask *m=edge;m;m=m->next){
                RomanShape a=local(m->shape,x,y);
                roman_clear_rect(coverage,0,0,count,1,0);
                if(m->path)roman_draw_path(coverage,(RomanWindow){0,0,count,1},m->path,x,y,
                    (RomanBrush){.color=0xffffffffu},m->even_odd,0,false);
                else roman_fill_box(coverage,(RomanWindow){0,0,count,1},&a,NULL,0xffffffffu);
                roman_mask_row(pixels,alpha,count);
            }
            roman_blend_row(d.pixels+(size_t)(y-s.oy)*d.stride+(x-s.ox),pixels,count,255);
        }
    }
}

static void emit(RomanTarget d,State s,const Paint *p)
{
    RomanWindow w=intersect(s.clip,p->shape.bounds);
    if(empty(w))return;
    if(p->path)s.clip=w;
    if(s.mask){
        w=(RomanWindow){floorf(w.left),floorf(w.top),ceilf(w.right),ceilf(w.bottom)};
        for(const Mask *m=s.mask;m;m=m->next)
            if(m->path || !contains(&m->shape,w)){masked(d,s,p,w);return;}
    }
    draw(d,s,p,s.ox,s.oy);
}

static AsterStatus image(RomanTarget d, const AsterDrawNode *n, State s, bool paint)
{
    const AsterImage *img=n->image;
    RomanTarget src={img->pixels,img->width,img->height,img->width};
    RomanWindow area={s.x,s.y,s.x+s.sx*img->width,s.y+s.sy*img->height};
    if(!roman_target_valid(src) || fabsf(s.x)>1048576 || fabsf(s.y)>1048576 ||
       area.right-s.x>1048576 || area.bottom-s.y>1048576 || src.pixels==d.pixels)return ASTER_UNSUPPORTED;
    if(paint)emit(d,s,&(Paint){.shape.bounds=area,.source=src,.nearest=n->image_sampling==ASTER_IMAGE_NEAREST});
    return ASTER_OK;
}

typedef struct { void *ptr; size_t bytes; } Buffer;
typedef struct {
    State state;
    Mask mask;
    Buffer clip, geometry, surface, layer, projection;
    RomanTarget parent;
    RomanWindow bounds;
    int x,y;
    unsigned opacity;
    uint32_t op;
    bool isolated, masked, whole, projected;
} Frame;

/* Reuse storage between siblings. The second walk is allocation-free, even
 * for nested layers. Each preflight visits the entire unclipped tile range. */
static AsterStatus reserve(Aster *owner,Buffer *b,size_t bytes,bool paint)
{
    if(!bytes)return ASTER_LIMIT;
    if(bytes<=b->bytes)return ASTER_OK;
    if(paint)return ASTER_LIMIT;
    aster_free(owner,b->ptr);
    b->ptr=aster_allocate(owner,bytes);
    b->bytes=b->ptr?bytes:0;
    return b->ptr?ASTER_OK:ASTER_NOMEM;
}

static State transform(State s,AsterTransform m)
{
    State r=s;
    r.sx=s.sx*m.a+s.c*m.b; r.b=s.b*m.a+s.sy*m.b;
    r.c=s.sx*m.c+s.c*m.d; r.sy=s.b*m.c+s.sy*m.d;
    r.x+=s.sx*m.e+s.c*m.f; r.y+=s.b*m.e+s.sy*m.f;
    return r;
}

static bool upright(State s)
{ return !s.b && !s.c && s.sx>0 && s.sy>0; }

static bool inverse(State s,RomanBrush *o)
{
    double det=(double)s.sx*s.sy-(double)s.b*s.c;
    if(!det)return false;
    o->a=s.sy/det; o->b=-s.b/det; o->c=-s.c/det; o->d=s.sx/det;
    o->e=-(o->a*s.x+o->c*s.y); o->f=-(o->b*s.x+o->d*s.y);
    return isfinite(o->a) && isfinite(o->b) && isfinite(o->c) &&
           isfinite(o->d) && isfinite(o->e) && isfinite(o->f);
}

static RomanWindow mapped(State s,AsterBounds b)
{
    RomanWindow w={INFINITY,INFINITY,-INFINITY,-INFINITY};
    if(!b.valid)return w;
    for(int i=0;i<4;i++){
        double x=i&1?b.x2:b.x1,y=i&2?b.y2:b.y1;
        float u=s.sx*x+s.c*y+s.x,v=s.b*x+s.sy*y+s.y;
        w.left=fminf(w.left,u);w.right=fmaxf(w.right,u);
        w.top=fminf(w.top,v);w.bottom=fmaxf(w.bottom,v);
    }
    return (RomanWindow){floorf(w.left),floorf(w.top),ceilf(w.right),ceilf(w.bottom)};
}

static AsterStatus append_path(RomanPath *path,const AsterPath *p,State s)
{
    if(p->count>8192)return ASTER_LIMIT;
    for(size_t i=0;i<p->count;i++){
        const AsterPathCommand *c=p->commands+i;
        if(c->op==ASTER_CLOSE){roman_close(path);continue;}
        float v[6];
        for(int j=0;j<(c->op==ASTER_CUBIC?6:2);j+=2){
            v[j]=s.sx*c->p[j]+s.c*c->p[j+1]+s.x;
            v[j+1]=s.b*c->p[j]+s.sy*c->p[j+1]+s.y;
            if(!(fabsf(v[j])<=1048576 && fabsf(v[j+1])<=1048576))return ASTER_LIMIT;
        }
        if(c->op==ASTER_MOVE)roman_move(path,v[0],v[1]);
        else if(c->op==ASTER_LINE)roman_line(path,v[0],v[1]);
        else roman_cubic(path,v);
    }
    return ASTER_OK;
}

/* Clip operands are evaluated as sample sets in Roman. A union must not
 * cancel opposite windings or double the opacity of overlapping edges. */
static AsterStatus operands(RomanPath *path,const AsterClip *region,State s,bool *empty_clip)
{
    bool intersection=region->kind==ASTER_CLIP_INTERSECTION_NODE;
    if(region->count>64)return ASTER_LIMIT;
    size_t prev=0;
    for(size_t i=0;i<region->count;i++){
        AsterTransform m;
        AsterPath *p;
        AsterFillRule rule;
        if(!aster_clip_simple(region->children[i],&p,&rule,&m))return ASTER_UNSUPPORTED;
        roman_operand(path,rule==ASTER_FILL_EVENODD,intersection);
        AsterStatus st=append_path(path,p,transform(s,m));
        if(st!=ASTER_OK)return st;
        size_t count=roman_finish(path);
        if(count>8192)return ASTER_LIMIT;
        if(intersection && count==prev){*empty_clip=true;return ASTER_OK;}
        prev=count;
    }
    return ASTER_OK;
}

static AsterStatus prepare(Aster *owner,Buffer *buf,const AsterPath *p,State s,
                           size_t stops,bool paint,RomanPath **out,
                           const AsterClip *region)
{
    size_t capacity=region?32:p->count;
    for(;;){
        AsterStatus status=reserve(owner,buf,roman_path_bytes(capacity,stops),paint);
        if(status!=ASTER_OK)return status;
        RomanPath *path=roman_path_begin(buf->ptr,capacity,stops);
        bool empty_clip=false;
        if(region)status=operands(path,region,s,&empty_clip);
        else status=append_path(path,p,s);
        if(status!=ASTER_OK)return status;
        if(empty_clip){*out=NULL;return ASTER_OK;}
        size_t needed=roman_finish(path);
        if(needed<=capacity){*out=path;return ASTER_OK;}
        capacity=needed;
    }
}

static AsterStatus gradient(State s,const AsterBrush *b,Paint *p)
{
    const AsterGradientOptions *opt=b->gradient;
    if(opt && opt->has_transform)s=transform(s,opt->transform);
    RomanBrush *o=&p->brush;
    if((double)s.sx*s.sy==(double)s.b*s.c){
        for(size_t i=0;i<b->stop_count;i++)roman_stop(p->path,i,b->stops[i].offset,0);
        return ASTER_OK;
    }
    if(!inverse(s,o))return ASTER_LIMIT;
    if(opt)o->spread=opt->spread==ASTER_SPREAD_REPEAT?2:opt->spread==ASTER_SPREAD_REFLECT?1:0;
    o->e-=b->x1;o->f-=b->y1;
    if(b->kind==ASTER_BRUSH_RADIAL){
        if(!b->radius)return ASTER_UNSUPPORTED;
        o->radial=true;
        if(opt && opt->has_focal){
            o->fx=(opt->focal_x-b->x1)/b->radius;
            o->fy=(opt->focal_y-b->y1)/b->radius;
            o->fr=opt->focal_radius/b->radius;
            if(!(fabsf(o->fx)<=1e8f && fabsf(o->fy)<=1e8f && o->fr<=1e8f))return ASTER_LIMIT;
        }
        o->a/=b->radius; o->b/=b->radius; o->c/=b->radius;
        o->d/=b->radius; o->e/=b->radius; o->f/=b->radius;
    }else{
        double x=(double)b->x2-b->x1,y=(double)b->y2-b->y1,den=x*x+y*y;
        if(!den)return ASTER_UNSUPPORTED;
        o->a=(o->a*x+o->b*y)/den;
        o->c=(o->c*x+o->d*y)/den;
        o->e=(o->e*x+o->f*y)/den;
    }
    if(!(fabsf(o->a)<=1e24f && fabsf(o->c)<=1e24f && fabsf(o->e)<=1e24f &&
         fabsf(o->b)<=1e24f && fabsf(o->d)<=1e24f && fabsf(o->f)<=1e24f))return ASTER_LIMIT;
    for(size_t i=0;i<b->stop_count;i++)
        roman_stop(p->path,i,b->stops[i].offset,argb(b->stops[i].color,s.alpha));
    return ASTER_OK;
}

/* A miter and round join coincide at a smooth SVG arc subdivision. Never
 * silently change the requested join on an actual corner. */
static bool smooth(const AsterPath *path)
{
    RomanShape box;
    if(read_box(path,(State){.sx=1,.sy=1},&box)){
        for(int i=0;i<4;i++)if(!box.rx[i] || !box.ry[i])return false;
        return true;
    }
    const AsterPathCommand *c=path->commands;
    for(size_t i=2;i<path->count;i++){
        if(c[i].op==ASTER_CLOSE && i+1==path->count && c[i-1].op==ASTER_CUBIC &&
           c[i-1].p[4]==c[0].p[0] && c[i-1].p[5]==c[0].p[1])continue;
        if(c[i].op!=ASTER_CUBIC || c[i-1].op!=ASTER_CUBIC)return false;
        const float *p=c[i-1].p,*q=c[i].p;
        float ax=p[4]-p[2],ay=p[5]-p[3],bx=q[0]-p[4],by=q[1]-p[5];
        float dot=ax*bx+ay*by;
        if(dot<=0 || fabsf(ax*by-ay*bx)>0.001f*dot)return false;
    }
    return true;
}

static AsterStatus vector(RomanTarget d,const AsterDrawNode *n,State s,bool paint,Frame *frame)
{
    const AsterPathStyle *style=&n->style;
    bool stroke=style->stroke.kind!=ASTER_BRUSH_NONE && style->stroke_width>0;
    bool fill=style->fill.kind!=ASTER_BRUSH_NONE;
    float scale=hypotf(s.sx,s.b);
    if(stroke && ((style->join!=ASTER_JOIN_ROUND && !smooth(n->path)) ||
       fabsf(hypotf(s.c,s.sy)-scale)>scale*0.00001f ||
       fabsf(s.sx*s.c+s.sy*s.b)>scale*scale*0.00001f ||
       (fill && s.alpha!=255)))return ASTER_UNSUPPORTED;
    Paint p={.even_odd=style->rule==ASTER_FILL_EVENODD};
    p.shape.bounds=mapped(s,aster_node_local_bounds(n));
    if(empty(intersect(s.clip,p.shape.bounds)))return ASTER_OK;
    size_t stops=style->fill.stop_count;
    if(stroke && style->stroke.stop_count>stops)stops=style->stroke.stop_count;
    AsterStatus status=prepare(n->graphics->owner,&frame->geometry,n->path,s,stops,paint,&p.path,NULL);
    if(status!=ASTER_OK)return status;
    RomanPath *outline=p.path;
    if(stroke && style->dash){
        const AsterStrokeDash *dash=style->dash;
        size_t capacity=n->path->count;
        for(;;){
            size_t bytes=roman_path_bytes(capacity,style->stroke.stop_count);
            status=reserve(n->graphics->owner,&frame->surface,bytes,paint);
            if(status!=ASTER_OK)return status;
            outline=roman_path_begin(frame->surface.ptr,capacity,style->stroke.stop_count);
            size_t needed=roman_dash(outline,p.path,dash->lengths,dash->count,dash->offset,scale);
            if(needed<=capacity)break;
            if(needed>8192)return ASTER_LIMIT;
            capacity=needed;
        }
    }
    for(unsigned pass=0;pass<2;++pass){
        if((pass && !stroke) || (!pass && !fill))continue;
        if(pass)p.path=outline;
        const AsterBrush *b=pass?&style->stroke:&style->fill;
        if(!roman_use_stops(p.path,b->kind==ASTER_BRUSH_SOLID?0:b->stop_count))return ASTER_LIMIT;
        p.brush=(RomanBrush){0};
        if(pass){
            p.width=style->stroke_width*scale;
            if(!(p.width>0 && p.width<=4096))return ASTER_LIMIT;
            p.flat=style->cap==ASTER_CAP_BUTT;
            p.brush.square=style->cap==ASTER_CAP_SQUARE;
        }
        if(b->kind==ASTER_BRUSH_SOLID)p.brush.color=argb(b->color,s.alpha);
        else{
            status=gradient(s,b,&p);
            if(status!=ASTER_OK)return status;
        }
        if(paint)emit(d,s,&p);
    }
    return ASTER_OK;
}

static AsterStatus texture(RomanTarget d,const AsterDrawNode *n,State s,bool paint,Frame *frame)
{
    const AsterImage *im=n->image;
    Paint p={.brush={.color=s.alpha<<24,.nearest=n->image_sampling==ASTER_IMAGE_NEAREST,
                     .texture={im->pixels,im->width,im->height,im->width}}};
    if(!roman_target_valid(p.brush.texture) || im->pixels==d.pixels)return ASTER_UNSUPPORTED;
    if(!inverse(s,&p.brush))return ASTER_LIMIT;
    float w=im->width,h=im->height;
    AsterPathCommand c[]={{ASTER_MOVE,{0,0}},{ASTER_LINE,{w,0}},{ASTER_LINE,{w,h}},
                          {ASTER_LINE,{0,h}},{ASTER_CLOSE,{0}}};
    AsterPath quad={.commands=c,.count=5};
    p.shape.bounds=mapped(s,(AsterBounds){0,0,w,h,true});
    AsterStatus status=prepare(n->graphics->owner,&frame->geometry,&quad,s,0,paint,&p.path,NULL);
    if(status==ASTER_OK && paint)emit(d,s,&p);
    return status;
}

/* Open round polylines, e.g. native form arrows. Limit the per-leaf
 * distance tests until we have a general edge-list stroker. */
static AsterStatus polyline(RomanTarget d,const AsterDrawNode *n,State s,bool paint)
{
    const AsterPathStyle *style=&n->style;
    const AsterPath *path=n->path;
    float width=style->stroke_width*s.sx;
    if(path->count<2 || path->count>ROMAN_LINE_MAX || style->dash ||
       style->stroke.kind!=ASTER_BRUSH_SOLID || style->cap!=ASTER_CAP_ROUND ||
       (path->count>2 && style->join!=ASTER_JOIN_ROUND) || s.sx!=s.sy ||
       !(width>0 && width<=4096))return ASTER_UNSUPPORTED;
    RomanVertex line[ROMAN_LINE_MAX];
    RomanWindow a={INFINITY,INFINITY,-INFINITY,-INFINITY};
    for(size_t i=0;i<path->count;i++){
        const AsterPathCommand *c=path->commands+i;
        if(c->op!=(i?ASTER_LINE:ASTER_MOVE))return ASTER_UNSUPPORTED;
        float x=c->p[0]*s.sx+s.x,y=c->p[1]*s.sy+s.y;
        if(!(fabsf(x)<=1048576 && fabsf(y)<=1048576))return ASTER_LIMIT;
        line[i]=(RomanVertex){x,y};
        a.left=fminf(a.left,x-width/2);a.right=fmaxf(a.right,x+width/2);
        a.top=fminf(a.top,y-width/2);a.bottom=fmaxf(a.bottom,y+width/2);
    }
    RomanWindow visible=intersect(a,s.clip);
    if(empty(visible))return ASTER_OK;
    if((visible.right-visible.left+1)*(visible.bottom-visible.top+1)*path->count>1048576)
        return ASTER_LIMIT;
    if(paint)emit(d,s,&(Paint){.shape.bounds=a,.line=line,.count=path->count,
        .width=width,.color=argb(style->stroke.color,s.alpha)});
    return ASTER_OK;
}

/* Aster supplies premultiplied source spans. Roman samples each row in
 * device coordinates, applying the path, ancestor clips and opacity. */
static AsterStatus raster(RomanTarget d,const AsterDrawNode *n,State s,bool paint,Frame *frame)
{
    RomanBrush inv;
    if(!inverse(s,&inv))return ASTER_LIMIT;
    RomanWindow w=intersect(s.clip,mapped(s,aster_path_bounds(n->path)));
    if(empty(w))return ASTER_OK;
    Paint p={.even_odd=n->style.rule==ASTER_FILL_EVENODD,
             .brush={.a=1,.d=1,.nearest=true,.color=s.alpha<<24}};
    AsterStatus st=prepare(n->graphics->owner,&frame->geometry,n->path,s,0,paint,&p.path,NULL);
    if(st!=ASTER_OK)return st;
    size_t width=fminf(256,ceilf(w.right)-floorf(w.left));
    st=reserve(n->graphics->owner,&frame->surface,width*sizeof(uint32_t),paint);
    if(st!=ASTER_OK || !paint)return st;
    uint32_t *row=frame->surface.ptr;
    for(int y=floorf(w.top);y<w.bottom;y++)for(int x=floorf(w.left);x<w.right;x+=256){
        int count=fminf(256,ceilf(w.right)-x);
        AsterRasterSpan span={inv.a*(x+.5)+inv.c*(y+.5)+inv.e,inv.b*(x+.5)+inv.d*(y+.5)+inv.f,
                              inv.a,inv.b,inv.c,inv.d,count};
        st=n->raster->sample(n->raster->context,&span,row);
        if(st!=ASTER_OK)return st;
        p.shape.bounds=(RomanWindow){x,y,x+count,y+1};
        p.brush.e=-x;p.brush.f=-y;
        p.brush.texture=(RomanTarget){row,count,1,count};
        emit(d,s,&p);
    }
    return ASTER_OK;
}

enum { TILE_W=128, TILE_H=64 };

/* A backdrop needs its neighbors before the first tile overwrites them. */
static bool reads_backdrop(const AsterDrawNode *root)
{
    const AsterDrawNode *p=root;
    for(;;){
        if(p->kind==ASTER_NODE_BACKDROP)return true;
        if(p->first){p=p->first;continue;}
        while(p!=root && !p->next)p=p->parent;
        if(p==root)return false;
        p=p->next;
    }
}

static AsterStatus backdrop(RomanTarget dst,const AsterDrawNode *n,State s,bool paint,Frame *frame)
{
    const AsterBackdropPayload *b=n->backdrop;
    if(!b || !b->op_count)return ASTER_INVALID;
    unsigned pad=0;
    AsterStatus status=aster_filter_halo(b->ops,b->op_count,&pad);
    if(status!=ASTER_OK)return status;
    if(pad>4096)return ASTER_LIMIT;
    RomanWindow rect=intersect(s.clip,mapped(s,aster_node_local_bounds(n)));
    if(empty(rect))return ASTER_OK;
    int l=floorf(rect.left),t=floorf(rect.top);
    int w=(int)ceilf(rect.right)-l,h=(int)ceilf(rect.bottom)-t;
    size_t area=(size_t)w*h;
    int tw=roman_tile_size(w,TILE_W),th=roman_tile_size(h,TILE_H);
    size_t tile=(size_t)(tw+2*pad)*(th+2*pad);
    if(w<=0 || h<=0 || (size_t)w>SIZE_MAX/(size_t)h || area>SIZE_MAX/4 ||
       tile>(SIZE_MAX/4-area)/2)return ASTER_LIMIT;
    status=reserve(n->graphics->owner,&frame->surface,(area+tile*(pad?2:1))*4,paint);
    if(!paint || status!=ASTER_OK)return status;
    RomanTarget target=dst;
    int ox=s.ox,oy=s.oy;
    if(b->use_parent_surface && s.behind.pixels){
        target=s.behind;ox=s.bx;oy=s.by;
    }
    uint32_t *copy=frame->surface.ptr,*work=copy+area;
    if(l<ox || t<oy || l+w>ox+target.width || t+h>oy+target.height)return ASTER_LIMIT;
    for(int y=0;y<h;y++)memcpy(copy+(size_t)y*w,target.pixels+(size_t)(t-oy+y)*target.stride+l-ox,(size_t)w*4);
    for(int y=0;y<h;y+=th)for(int x=0;x<w;x+=tw){
        int width=roman_tile_size(w-x,tw),height=roman_tile_size(h-y,th);
        int pw=width+2*pad,ph=height+2*pad;
        roman_halo(work,pw,ph,copy,w,h,x-(int)pad,y-(int)pad);
        for(size_t i=0;i<b->op_count;i++){
            AsterFilterOp op=b->ops[i];
            if(op.kind==ASTER_FILTER_BLUR && op.amount>0){
                AsterBlurPlan plan;
                status=aster_blur_plan(op.amount,&plan);
                if(status!=ASTER_OK)return status;
                status=aster_backend_blur(n->graphics->owner,&plan,(uint8_t *)work,(uint8_t *)(work+tile),pw,ph,4);
                if(status!=ASTER_OK)return status;
            }else if(op.kind!=ASTER_FILTER_BLUR){
                float matrix[20];
                if(!aster_filter_op_matrix(op,matrix))return ASTER_INVALID;
                roman_matrix(work,(size_t)pw*ph,matrix);
            }
        }
        /* Sample the inner rectangle only. A tight staging row avoids
         * requiring padding beyond the end of the halo allocation. */
        for(int j=0;j<height;j++){
            int px=l+x,py=t+y+j;
            uint32_t *p=work+(size_t)(j+pad)*pw+pad;
            emit(dst,s,&(Paint){.shape.bounds={px,py,px+width,py+1},
                               .source={p,width,1,width},.nearest=true});
        }
    }
    return ASTER_OK;
}

typedef struct {
    State output;
    RomanWindow window;
    double inverse[9];
} Projection;

/* Render once in local space. Project in strips so no second full-size
 * destination or intermediate image is required. */
static AsterStatus project_setup(Frame *frame,const AsterDrawNode *n,State *s,bool paint)
{
    const AsterPerspPayload *p=n->persp;
    AsterRect b=p->bounds;
    double sx=hypot(s->sx,s->b),sy=hypot(s->c,s->sy);
    double width=ceil(b.width*sx),height=ceil(b.height*sy);
    if(!(width>=1 && width<=4096 && height>=1 && height<=4096))return ASTER_LIMIT;
    const double *h=p->h;
    double f[9];
    for(int k=0;k<3;k++){
        f[k]=s->sx*h[k]+s->c*h[k+3]+s->x*h[k+6];
        f[k+3]=s->b*h[k]+s->sy*h[k+3]+s->y*h[k+6];
        f[k+6]=h[k+6];
    }
    for(int k=0;k<4;++k){
        double x=b.x+(k&1?b.width:0),y=b.y+(k&2?b.height:0);
        if(!(h[6]*x+h[7]*y+h[8]>1e-4))return ASTER_LIMIT;
    }
    AsterStatus status=reserve(n->graphics->owner,&frame->projection,sizeof(Projection),paint);
    if(status!=ASTER_OK)return status;
    Projection *out=frame->projection.ptr;
    out->output=*s;
    out->window=intersect(s->clip,mapped(*s,aster_node_local_bounds(n)));
    if(!roman_inverse3(f,out->inverse))return ASTER_LIMIT;
    for(int k=0;k<3;++k){
        out->inverse[k]=(out->inverse[k]-b.x*out->inverse[k+6])*sx;
        out->inverse[k+3]=(out->inverse[k+3]-b.y*out->inverse[k+6])*sy;
    }
    frame->bounds=(RomanWindow){0,0,width,height};
    *s=(State){.sx=sx,.sy=sy,.x=-b.x*sx,.y=-b.y*sy,.clip={0,0,b.width*sx,b.height*sy},.alpha=255};
    return ASTER_OK;
}

static void project_finish(Frame *frame,RomanTarget src)
{
    Projection *p=frame->projection.ptr;
    RomanWindow w=p->window;
    if(empty(w))return;
    State s=p->output;
    uint32_t row[TILE_W];
    for(int y=floorf(w.top);y<w.bottom;y++)for(int x=floorf(w.left);x<w.right;x+=TILE_W){
        int count=roman_tile_size((int)ceilf(w.right)-x,TILE_W);
        roman_project_row(row,count,src.pixels,src.width,src.height,src.stride,p->inverse,x,y);
        if(frame->op==ROMAN_OVER){
            emit(frame->parent,s,&(Paint){.shape.bounds={x,y,x+count,y+1},.source={row,count,1,count},.nearest=true});
        }else{
            uint32_t coverage[TILE_W]={0};
            State local=s;local.ox=x;local.oy=y;
            emit((RomanTarget){coverage,count,1,count},local,
                 &(Paint){.shape.bounds={x,y,x+count,y+1},.source={row,count,1,count},.nearest=true});
            roman_layer_row(frame->parent.pixels+(size_t)(y-s.oy)*frame->parent.stride+x-s.ox,
                            coverage,NULL,count,255,frame->op);
        }
    }
}

static AsterStatus primitive(RomanTarget d,const AsterDrawNode *n,State s,bool paint,Frame *frame)
{
    if(n->kind==ASTER_NODE_BACKDROP)return backdrop(d,n,s,paint,frame);
    if(n->kind==ASTER_NODE_RASTER)return raster(d,n,s,paint,frame);
    if(n->kind==ASTER_NODE_IMAGE)
        return upright(s)?image(d,n,s,paint):texture(d,n,s,paint,frame);
    if(n->kind!=ASTER_NODE_PATH)return ASTER_UNSUPPORTED;
    const AsterPathStyle *style=&n->style;
    bool stroke=style->stroke.kind!=ASTER_BRUSH_NONE && style->stroke_width>0;
    bool fill=style->fill.kind!=ASTER_BRUSH_NONE;
    if((!fill && !stroke) || !n->path->count)return ASTER_OK;
    if(fill && !stroke && upright(s) && style->fill.kind!=ASTER_BRUSH_SOLID){
        Paint p={.gradient_box=true};
        if(read_box(n->path,s,&p.shape)){
            size_t count=style->fill.stop_count;
            AsterStatus st=reserve(n->graphics->owner,&frame->geometry,roman_path_bytes(0,count),paint);
            if(st!=ASTER_OK)return st;
            p.path=roman_path_begin(frame->geometry.ptr,0,count);
            st=gradient(s,&style->fill,&p);
            if(st==ASTER_OK && paint)emit(d,s,&p);
            return st;
        }
    }
    if(!upright(s) || (fill && style->fill.kind!=ASTER_BRUSH_SOLID) ||
       (stroke && (style->dash || style->stroke.kind!=ASTER_BRUSH_SOLID)))
        return vector(d,n,s,paint,frame);
    if(stroke && !fill && n->path->commands[n->path->count-1].op==ASTER_LINE &&
       style->cap==ASTER_CAP_ROUND && style->join==ASTER_JOIN_ROUND && !style->dash &&
       n->path->count<=ROMAN_LINE_MAX){
        AsterStatus st=polyline(d,n,s,paint);
        if(st!=ASTER_UNSUPPORTED)return st;
    }
    RomanShape box,inner;
    bool ring=n->path->count==20 && style->rule==ASTER_FILL_EVENODD;
    if(ring){
        AsterPath one={.commands=n->path->commands,.count=10};
        if(!read_box(&one,s,&box))return vector(d,n,s,paint,frame);
        one.commands+=10;
        if(!read_box(&one,s,&inner))return vector(d,n,s,paint,frame);
        RomanWindow a=box.bounds, b=inner.bounds;
        if(b.left<a.left || b.top<a.top || b.right>a.right || b.bottom>a.bottom)
            return vector(d,n,s,paint,frame);
    }else if(!read_box(n->path,s,&box))return vector(d,n,s,paint,frame);
    if(paint && fill)emit(d,s,&(Paint){.shape=box,.hole=ring?&inner:NULL,.color=argb(style->fill.color,s.alpha)});
    if(stroke){
        if(ring || s.sx!=s.sy ||
           (fill && s.alpha!=255) || style->join==ASTER_JOIN_BEVEL)return ASTER_UNSUPPORTED;
        float q=style->stroke_width*s.sx/2;
        RomanWindow a=box.bounds;
        if(!(q>0 && q<=2048) || a.right-a.left+2*q>1048576 || a.bottom-a.top+2*q>1048576 ||
           a.left-q < -1048576 || a.top-q < -1048576)return ASTER_UNSUPPORTED;
        inner=box;
        box.bounds=(RomanWindow){a.left-q,a.top-q,a.right+q,a.bottom+q};
        inner.bounds=(RomanWindow){a.left+q,a.top+q,a.right-q,a.bottom-q};
        for(unsigned i=0;i<4;i++){
            if(fabsf(box.rx[i]-box.ry[i])>0.001f)return ASTER_UNSUPPORTED;
            float r=box.rx[i];
            if(!r && style->join==ASTER_JOIN_MITER && style->miter_limit>0 &&
               style->miter_limit<1.414214f)return ASTER_UNSUPPORTED;
            if(r+q>2048)return ASTER_UNSUPPORTED;
            box.rx[i]=box.ry[i]=r || style->join==ASTER_JOIN_ROUND?r+q:0;
            inner.rx[i]=inner.ry[i]=fmaxf(0,r-q);
        }
        if(paint)emit(d,s,&(Paint){.shape=box,.hole=empty(inner.bounds)?NULL:&inner,.color=argb(style->stroke.color,s.alpha)});
    }
    return ASTER_OK;
}

/* Projected leaves need bounds in source space. Keep cached scene bounds intact. */
static AsterStatus draw_leaf(RomanTarget d,const AsterDrawNode *n,State s,bool paint,Frame *frame)
{
    if(!n->persp)return primitive(d,n,s,paint,frame);
    AsterDrawNode leaf=*n;
    leaf.persp=NULL;
    leaf.bounds_valid=false;
    return primitive(d,&leaf,s,paint,frame);
}

/* Isolate overlapping children in a bounded target. Keep geometry in global
 * device coordinates so clipping and sampling are invariant across tiles. */
static RomanTarget begin_tile(Frame *f)
{
    int width=f->bounds.right-f->x,height=f->bounds.bottom-f->y;
    if(!f->whole){
        width=roman_tile_size(width,TILE_W);
        height=roman_tile_size(height,f->masked?TILE_H/2:TILE_H);
    }
    RomanTarget tile={f->layer.ptr,width,height,width};
    roman_clear_rect(tile,0,0,width,height,0);
    return tile;
}

static bool next_tile(Frame *f,RomanTarget *dst)
{
    RomanTarget tile=*dst,parent=f->parent;
    if(f->projected){
        if(f->masked)roman_mask_row(tile.pixels,f->layer.ptr,tile.width*tile.height);
        project_finish(f,tile);
        *dst=parent;
        return false;
    }
    int x=f->x-f->state.ox,y=f->y-f->state.oy;
    for(int j=0;j<tile.height;j++){
        size_t i=(size_t)j*tile.stride;
        roman_layer_row(parent.pixels+(size_t)(y+j)*parent.stride+x,tile.pixels+i,
                        f->masked?(uint32_t *)f->layer.ptr+i:NULL,tile.width,f->opacity,f->op);
    }
    if(!roman_tile_next(&f->x,&f->y,tile.width,tile.height,f->bounds.left,f->bounds.right,f->bounds.bottom)){
        *dst=parent;return false;
    }
    *dst=begin_tile(f);
    return true;
}

static AsterStatus node(RomanTarget d,const AsterDrawNode *n,State s,bool paint,Frame *frame,bool *descend)
{
    if(!n->opacity)return ASTER_OK;
    if(n->blend_mode>ASTER_BLEND_LUMINOSITY ||
       (n->mask_source && (!n->parent || n!=n->parent->first || !n->next)))
        return ASTER_UNSUPPORTED;
    s=transform(s,n->transform);
    if(!isfinite(s.sx) || !isfinite(s.sy) || !isfinite(s.b) || !isfinite(s.c) ||
       !isfinite(s.x) || !isfinite(s.y))return ASTER_LIMIT;
    if((double)s.sx*s.sy==(double)s.b*s.c)return ASTER_OK;
    s.alpha=(s.alpha*n->opacity+127)/255;
    if(n->clip || n->clip_region){
        const AsterClip *region=n->clip_region;
        AsterPath *clip=n->clip;
        AsterFillRule rule=n->clip_rule;
        State cs=s;
        while(region && region->count==1){
            if(region->kind==ASTER_CLIP_TRANSFORM_NODE)cs=transform(cs,region->transform);
            region=region->children[0];
        }
        if(region && region->kind==ASTER_CLIP_PATH_NODE){
            clip=region->path;
            rule=region->rule;
            region=NULL;
        }
        Mask *mask=&frame->mask;
        *mask=(Mask){0};
        if(region?!region->count:!clip->count)return ASTER_OK;
        bool complex=region || !upright(cs) || !read_box(clip,cs,&mask->shape);
        if(complex){
            AsterStatus status=prepare(n->graphics->owner,&frame->clip,clip,cs,0,paint,&mask->path,region);
            if(status!=ASTER_OK)return status;
            if(!mask->path)return ASTER_OK;
            mask->shape.bounds=mapped(cs,region?aster_clip_bounds(region):aster_path_bounds(clip));
            mask->even_odd=rule==ASTER_FILL_EVENODD;
        }
        RomanWindow rect=mask->shape.bounds;
        for(unsigned i=0;i<4;i++)if(complex || (mask->shape.rx[i] && mask->shape.ry[i])){
            mask->next=s.mask;s.mask=mask;
            rect=(RomanWindow){floorf(rect.left),floorf(rect.top),ceilf(rect.right),ceilf(rect.bottom)};
            break;
        }
        s.clip=intersect(s.clip,rect);
        if(empty(s.clip))return ASTER_OK;
    }
    bool group=n->kind==ASTER_NODE_GROUP;
    if(group && !n->first)return ASTER_OK;
    frame->masked=group && n->first->mask_source;
    frame->projected=n->persp!=NULL;
    if(group && !frame->projected && !frame->masked && n->blend_mode!=ASTER_BLEND_NORMAL &&
       !s.mask && n->first==n->last && n->first->kind==ASTER_NODE_IMAGE &&
       !n->first->clip && !n->first->clip_region && !n->first->persp &&
       n->first->blend_mode==ASTER_BLEND_NORMAL && n->first->opacity==255){
        const AsterDrawNode *c=n->first;
        const AsterImage *im=c->image;
        State cs=transform(s,c->transform);
        RomanTarget src=im?(RomanTarget){im->pixels,im->width,im->height,im->width}:(RomanTarget){0};
        if(upright(cs) && cs.sx==1 && cs.sy==1 &&
           fabsf(cs.x)<=1048576 && fabsf(cs.y)<=1048576 &&
           cs.x==(int)cs.x && cs.y==(int)cs.y &&
           s.clip.left==(int)s.clip.left && s.clip.top==(int)s.clip.top &&
           s.clip.right==(int)s.clip.right && s.clip.bottom==(int)s.clip.bottom &&
           roman_target_valid(src) && im->pixels!=d.pixels){
            if(paint){
                int ix=(int)cs.x, iy=(int)cs.y;
                int l=ix>(int)s.clip.left?ix:(int)s.clip.left;
                int t=iy>(int)s.clip.top?iy:(int)s.clip.top;
                int r=ix+src.width<(int)s.clip.right?ix+src.width:(int)s.clip.right;
                int b=iy+src.height<(int)s.clip.bottom?iy+src.height:(int)s.clip.bottom;
                if(l<r && t<b){
                    const uint32_t ops[]={ROMAN_OVER,ROMAN_MULTIPLY,ROMAN_SCREEN,ROMAN_OVERLAY,
                                          ROMAN_DARKEN,ROMAN_LIGHTEN,ROMAN_ADD,ROMAN_DST_OUT,
                                          ROMAN_COLOR_DODGE,ROMAN_COLOR_BURN,ROMAN_HARD_LIGHT,
                                          ROMAN_SOFT_LIGHT,ROMAN_DIFFERENCE,ROMAN_EXCLUSION,
                                          ROMAN_HUE,ROMAN_SATURATION,ROMAN_COLOR,
                                          ROMAN_LUMINOSITY};
                    uint32_t op=ops[n->blend_mode];
                    for(int j=t;j<b;j++)
                        roman_layer_row(d.pixels+(size_t)(j-s.oy)*d.stride+(l-s.ox),
                                        src.pixels+(size_t)(j-iy)*src.stride+(l-ix),
                                        NULL,r-l,s.alpha,op);
                }
            }
            return ASTER_OK;
        }
    }
    frame->isolated=frame->projected || frame->masked || n->blend_mode!=ASTER_BLEND_NORMAL ||
        (s.alpha!=255 && (group?n->first!=n->last:
         n->kind==ASTER_NODE_PATH && n->style.fill.kind && n->style.stroke.kind));
    if(frame->isolated){
        RomanWindow w=intersect(s.clip,mapped(s,aster_node_local_bounds(n)));
        if(empty(w))return ASTER_OK;
        w=(RomanWindow){floorf(w.left),floorf(w.top),ceilf(w.right),ceilf(w.bottom)};
        frame->opacity=s.alpha;
        frame->bounds=w;
        frame->whole=frame->projected || (group && reads_backdrop(n));
        if(frame->projected){
            AsterStatus st=project_setup(frame,n,&s,paint);
            if(st!=ASTER_OK)return st;
            w=frame->bounds;
        }else{
            s.behind=d;s.bx=s.ox;s.by=s.oy;
        }
        size_t width=w.right-w.left,height=w.bottom-w.top;
        if(!frame->whole){
            width=roman_tile_size(width,TILE_W);
            height=roman_tile_size(height,frame->masked?TILE_H/2:TILE_H);
        }
        if(!height || width>SIZE_MAX/8/height)return ASTER_LIMIT;
        size_t bytes=width*height*sizeof(uint32_t)*(frame->masked?2:1);
        AsterStatus st=reserve(n->graphics->owner,&frame->layer,bytes,paint);
        if(st!=ASTER_OK)return st;
        const uint32_t ops[]={ROMAN_OVER,ROMAN_MULTIPLY,ROMAN_SCREEN,ROMAN_OVERLAY,
                              ROMAN_DARKEN,ROMAN_LIGHTEN,ROMAN_ADD,ROMAN_DST_OUT,
                              ROMAN_COLOR_DODGE,ROMAN_COLOR_BURN,ROMAN_HARD_LIGHT,
                              ROMAN_SOFT_LIGHT,ROMAN_DIFFERENCE,ROMAN_EXCLUSION,
                              ROMAN_HUE,ROMAN_SATURATION,ROMAN_COLOR,
                              ROMAN_LUMINOSITY};
        frame->op=ops[n->blend_mode];
        frame->parent=d;
        frame->bounds=w;
        frame->x=w.left;frame->y=w.top;
        s.alpha=255;
    }
    frame->state=s;
    if(group){*descend=true;return ASTER_OK;}
    if(!frame->isolated || !paint)return draw_leaf(d,n,s,paint,frame);
    RomanTarget tile=begin_tile(frame);
    do{
        State local=s;
        local.ox=frame->x;local.oy=frame->y;
        local.clip=intersect(s.clip,(RomanWindow){local.ox,local.oy,local.ox+tile.width,local.oy+tile.height});
        AsterStatus st=draw_leaf(tile,n,local,true,frame);
        if(st!=ASTER_OK)return st;
    }while(next_tile(frame,&tile));
    return ASTER_OK;
}

/* Aster allows 256 nested groups. Walk them iteratively on MCU stacks. */
static AsterStatus walk(RomanTarget d,const AsterDrawNode *root,State initial,bool paint,
                        Frame *frames,size_t count,bool *more)
{
    size_t depth=0;
    const AsterDrawNode *n=root;
    for(;;){
        if(depth==count){*more=true;return ASTER_LIMIT;}
        bool descend=false;
        State s=depth?frames[depth-1].state:initial;
        if(paint && depth && frames[depth-1].isolated){
            Frame *f=frames+depth-1;
            s.ox=f->x;s.oy=f->y;
            s.clip=intersect(s.clip,(RomanWindow){f->x,f->y,f->x+d.width,f->y+d.height});
        }
        AsterStatus st=node(d,n,s,paint,frames+depth,&descend);
        if(st!=ASTER_OK)return st;
        if(descend){
            if(paint && frames[depth].isolated)d=begin_tile(frames+depth);
            n=n->first;depth++;continue;
        }
        for(;;){
            if(n==root)return ASTER_OK;
            if(n->next){
                /* The private first child produces coverage. Keep it in the
                 * first half of the tile and draw all content into the second. */
                if(paint && n->mask_source){
                    d.pixels+=(size_t)d.stride*d.height;
                    roman_clear_rect(d,0,0,d.width,d.height,0);
                }
                n=n->next;break;
            }
            n=n->parent;depth--;
            if(paint && frames[depth].isolated && next_tile(frames+depth,&d)){
                n=n->first;depth++;break;
            }
        }
    }
}

static void release(Aster *a,Frame *frames,size_t count,Frame *local)
{
    for(size_t i=0;i<count;i++){
        aster_free(a,frames[i].clip.ptr);
        aster_free(a,frames[i].geometry.ptr);
        aster_free(a,frames[i].surface.ptr);
        aster_free(a,frames[i].layer.ptr);
        aster_free(a,frames[i].projection.ptr);
    }
    if(frames!=local)aster_free(a,frames);
}

static AsterStatus render(AsterGraphics *g,AsterColor clear,bool clear_target)
{
    AsterDrawTarget t=g->target;
    RomanTarget d={t.pixels,t.width,t.height,t.stride_pixels};
    if(!roman_target_valid(d))return ASTER_LIMIT;
    AsterPixelRect r=g->region.width?g->region:(AsterPixelRect){0,0,t.width,t.height};
    /* The previous frame contains already filtered pixels. For damage replay
     * reconstruct the input before filtering, then publish the requested crop. */
    AsterPixelRect requested=r;
    RomanTarget original=d;
    bool replay=clear_target && (r.width!=t.width || r.height!=t.height) && reads_backdrop(g->root);
    if(replay)r=(AsterPixelRect){0,0,t.width,t.height};
    State s={.clip={r.x,r.y,r.x+r.width,r.y+r.height},.sx=1,.sy=1,.alpha=255};
    Frame local[6], *frames=local;
    size_t count=sizeof(local)/sizeof(local[0]);
    bool more;
    AsterStatus st;
    for(;;){
        for(size_t i=0;i<count;i++)frames[i]=(Frame){0};
        more=false;
        st=walk(d,g->root,s,false,frames,count,&more);
        if(!more || count>=257)break;
        release(g->owner,frames,count,local);
        count=count<129?count*2:257;
        frames=aster_allocate(g->owner,count*sizeof(*frames));
        if(!frames)return ASTER_NOMEM;
    }
    if(st==ASTER_OK && replay){
        d.stride=d.width;
        d.pixels=aster_allocate(g->owner,(size_t)d.width*d.height*4);
        if(!d.pixels)st=ASTER_NOMEM;
    }
    if(st==ASTER_OK){
        if(clear_target)roman_clear_rect(d,r.x,r.y,r.width,r.height,argb(clear,255));
        st=walk(d,g->root,s,true,frames,count,&more);
    }
    if(replay && d.pixels!=original.pixels){
        if(st==ASTER_OK)for(uint32_t y=requested.y;y<requested.y+requested.height;y++)
            memcpy(original.pixels+(size_t)y*original.stride+requested.x,
                   d.pixels+(size_t)y*d.stride+requested.x,requested.width*4);
        aster_free(g->owner,d.pixels);
    }
    release(g->owner,frames,count,local);
    return st;
}

static AsterStatus create(AsterGraphics *g){(void)g;return ASTER_OK;}
static void reset(AsterGraphics *g){(void)g;}
const AsterGraphicsBackend aster_roman_backend={create,render,reset,reset,aster_pixels_composite};
