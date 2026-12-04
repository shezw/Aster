/* Aster | CSS box border bands and patterned strokes | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include <math.h>

/* An inset contour uses the same cubic corners as the background clip.
 * The adjoining widths determine where each corner changes side. */
typedef struct { AsterPathCommand path[10]; float split[4]; } Contour;
typedef struct { float x,y; } Point;
typedef struct { Point a,b,c,d; } Curve;

static Point between(Point a,Point b,float t)
{
    return (Point){a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t};
}

typedef enum { OUTER, INNER, CENTER, BEVEL, FIRST_STRIPE, LAST_STRIPE } Depth;

static void contour(const ViewNode *node,double radii[4][2],Depth depth,Contour *out)
{
    double inset[4],inner[4][2];
    for(unsigned i=0;i<4;++i){
        double w=node->box.border[i];
        switch(depth){
        case OUTER: inset[i]=0;break;
        case INNER: inset[i]=w;break;
        case CENTER: inset[i]=w*.5;break;
        case BEVEL: inset[i]=w>=2?floor(w*.5):w;break;
        case FIRST_STRIPE: inset[i]=round(w/3);break;
        case LAST_STRIPE: inset[i]=w-round(w/3);break;
        }
    }
    double w=view_box_border_width(&node->box)-inset[VIEW_LEFT]-inset[VIEW_RIGHT];
    double h=view_box_border_height(&node->box)-inset[VIEW_TOP]-inset[VIEW_BOTTOM];
    w=fmax(0,w);h=fmax(0,h);
    for(unsigned i=0;i<4;++i){
        double previous=node->box.border[(i+3)%4],sum=previous+node->box.border[i];
        out->split[i]=sum>0?(float)(previous/sum):.5f;
        inner[i][0]=fmax(0,radii[i][0]-inset[i==0 || i==3?VIEW_LEFT:VIEW_RIGHT]);
        inner[i][1]=fmax(0,radii[i][1]-inset[i<2?VIEW_TOP:VIEW_BOTTOM]);
        if(!inner[i][0] || !inner[i][1])inner[i][0]=inner[i][1]=0;
    }
    double rh=fmax(inner[0][0]+inner[1][0],inner[2][0]+inner[3][0]);
    double rv=fmax(inner[0][1]+inner[3][1],inner[1][1]+inner[2][1]);
    double scale=fmin(rh>w?w/rh:1,rv>h?h/rv:1);
    for(unsigned i=0;i<4;++i){inner[i][0]*=scale;inner[i][1]*=scale;}
    view_round_rect(out->path,node->x+inset[VIEW_LEFT],node->y+inset[VIEW_TOP],w,h,inner);
}

static Curve half_corner(const Contour *contour,unsigned corner,bool second)
{
    unsigned end=((corner+3)%4)*2+2;
    const float *start=contour->path[end-1].p,*p=contour->path[end].p;
    Point a={start[0],start[1]},b={p[0],p[1]},c={p[2],p[3]},d={p[4],p[5]};
    float t=contour->split[corner];
    Point ab=between(a,b,t),bc=between(b,c,t),cd=between(c,d,t);
    Point left=between(ab,bc,t),right=between(bc,cd,t),split=between(left,right,t);
    return second?(Curve){split,right,cd,d}:(Curve){a,ab,left,split};
}

static Curve reverse(Curve c)
{
    return (Curve){c.d,c.c,c.b,c.a};
}

static AsterPathCommand cubic(Curve c)
{
    return (AsterPathCommand){ASTER_CUBIC,{c.b.x,c.b.y,c.c.x,c.c.y,c.d.x,c.d.y}};
}

static void edge(const Contour *c,unsigned side,bool backwards,AsterPathCommand out[4])
{
    Curve first=half_corner(c,side,true),last=half_corner(c,(side+1)%4,false);
    if(backwards){Curve tmp=first;first=reverse(last);last=reverse(tmp);}
    out[0]=(AsterPathCommand){backwards?ASTER_LINE:ASTER_MOVE,{first.a.x,first.a.y}};
    out[1]=cubic(first);
    out[2]=(AsterPathCommand){ASTER_LINE,{last.a.x,last.a.y}};
    out[3]=cubic(last);
}

static AsterStatus make_path(AsterView *v,const AsterPathCommand *commands,size_t count,AsterPath **path)
{
    AsterStatus status=aster_path_create(v->graphics,path);
    return status==ASTER_OK?aster_path_set(*path,commands,count):status;
}

static void side_band(const Contour *outer,const Contour *inner,unsigned side,AsterPathCommand commands[9])
{
    edge(outer,side,false,commands);
    edge(inner,side,true,commands+4);
    commands[8]=(AsterPathCommand){ASTER_CLOSE,{0}};
}

static AsterStatus append(AsterView *v,AsterDrawNode *parent,AsterPath *path,const AsterPathStyle *style,ViewPaintInk ink)
{
    AsterDrawNode *draw=NULL;
    AsterStatus status=aster_draw_path(v->graphics,path,style,&draw);
    if(status==ASTER_OK)status=aster_draw_append(parent,draw);
    return status==ASTER_OK?view_paint_bind_ink(v,draw,ink):status;
}

static AsterStatus fill_band(AsterView *v,AsterDrawNode *parent,const Contour *outer,const Contour *inner,
    unsigned side,AsterColor color,ViewPaintInk ink)
{
    AsterPathCommand commands[20];
    size_t count=0;
    AsterFillRule rule=ASTER_FILL_NONZERO;
    if(ink.mask==15){
        memcpy(commands,outer->path,sizeof(outer->path));
        memcpy(commands+10,inner->path,sizeof(inner->path));
        count=20;rule=ASTER_FILL_EVENODD;
    }else{
        side_band(outer,inner,side,commands);
        count=9;
        /* Join adjacent faces of equal ink in one native fill. Compositing
         * two antialiased polygons would let the background leak through. */
        if(ink.mask){
            side_band(outer,inner,side==VIEW_TOP?VIEW_LEFT:VIEW_BOTTOM,commands+count);
            count+=9;
        }
    }
    AsterPath *path=NULL;
    AsterStatus status=make_path(v,commands,count,&path);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color},.rule=rule};
    return status==ASTER_OK?append(v,parent,path,&style,ink):status;
}

AsterColor view_bevel_color(AsterColor c,bool dark)
{
    if(dark)return (AsterColor){c.r*2/3,c.g*2/3,c.b*2/3,c.a};
    return (AsterColor){(2*c.r+255)/3,(2*c.g+255)/3,(2*c.b+255)/3,c.a};
}

/* Fit an integral number of repeats to a closed loop. Otherwise the final
 * round cap can land on the first dot. Straight lengths are exact; the
 * Ramanujan quarter-ellipse estimate suffices for native stroke dashing. */
static double perimeter(const Contour *c)
{
    const AsterPathCommand *p=c->path;
    double length=0;
    for(unsigned i=1;i<9;i+=2){
        double sx=p[i].p[0],sy=p[i].p[1];
        double from_x=i==1?p[0].p[0]:p[i-1].p[4];
        double from_y=i==1?p[0].p[1]:p[i-1].p[5];
        length+=hypot(sx-from_x,sy-from_y);
        double a=fabs(p[i+1].p[4]-sx),b=fabs(p[i+1].p[5]-sy);
        if(a+b>0){
            double q=(a-b)/(a+b),h=q*q;
            length+=.7853981633974483*(a+b)*(1+3*h/(10+sqrt(4-3*h)));
        }
    }
    return length;
}

static AsterStatus patterned(AsterView *v,AsterDrawNode *parent,const Contour *outer,const Contour *inner,
    const Contour *center,unsigned side,double width,AsterColor color,bool dotted,bool all,bool continuous,ViewPaintInk ink)
{
    AsterPath *line=NULL,*clip=NULL;
    AsterDrawNode *group=NULL;
    AsterStatus status;
    if(all){
        AsterPathCommand ring[20];
        memcpy(ring,outer->path,sizeof(outer->path));
        memcpy(ring+10,inner->path,sizeof(inner->path));
        status=make_path(v,ring,20,&clip);
    }else{
        AsterPathCommand commands[9];
        side_band(outer,inner,side,commands);
        status=make_path(v,commands,9,&clip);
    }
    if(status==ASTER_OK){
        if(continuous)status=make_path(v,center->path,10,&line);
        else{
            AsterPathCommand commands[4];
            edge(center,side,false,commands);
            status=make_path(v,commands,4,&line);
        }
    }
    if(status==ASTER_OK)status=aster_draw_group(v->graphics,&group);
    if(status==ASTER_OK)status=aster_draw_append(parent,group);
    if(status==ASTER_OK)status=aster_draw_clip(group,clip,ASTER_FILL_EVENODD);
    double period=(dotted?2:6)*width;
    if(continuous){
        double length=perimeter(center);
        if(length>0)period=length/fmax(1,round(length/period));
    }
    double lengths[]={dotted?0:period*.5,dotted?period:period*.5};
    AsterStrokeDash dash={.lengths=lengths,.count=2};
    AsterPathStyle paint={.stroke={.kind=ASTER_BRUSH_SOLID,.color=color},.dash=&dash,
        .stroke_width=(float)width,.cap=dotted?ASTER_CAP_ROUND:ASTER_CAP_BUTT,.join=ASTER_JOIN_MITER,.miter_limit=4};
    return status==ASTER_OK?append(v,group,line,&paint,ink):status;
}

AsterStatus view_styled_border(AsterView *v,const ViewNode *node,uint32_t index,AsterDrawNode *parent,double radii[4][2])
{
    const CssComputed *s=node->style;
    Contour outer,inner,center;
    contour(node,radii,OUTER,&outer);
    contour(node,radii,INNER,&inner);

    const CssProperty first=CSS_BORDER_TOP_STYLE;
    bool same_shape=true,same_color=true;
    AsterColor first_color=view_paint_color(s,CSS_BORDER_TOP_COLOR);
    for(unsigned side=0;side<4;++side){
        AsterColor c=view_paint_color(s,(CssProperty)(CSS_BORDER_TOP_COLOR+side));
        if(node->box.border[side]!=node->box.border[0] || s->values[first+side].keyword!=s->values[first].keyword)
            same_shape=false;
        if(memcmp(&first_color,&c,sizeof(c)))same_color=false;
    }
    bool uniform=same_shape && same_color;
    for(unsigned side=0;side<4;++side){
        double width=node->box.border[side];
        if(width<=0)continue;
        CssProperty p=(CssProperty)(first+side);
        ViewPaintInk ink={.node=index,.property=(CssProperty)(CSS_BORDER_TOP_COLOR+side)};
        AsterColor c=view_paint_color(s,ink.property);
        if(!c.a && !(s->animation_active&(uniform?0xf0u:(1u<<(4+side)))))continue;
        bool dotted=css_computed_keyword(s,p,"dotted"),dashed=css_computed_keyword(s,p,"dashed");
        AsterStatus status;
        if(dotted || dashed){
            contour(node,radii,CENTER,&center);
            ink.stroke=true;ink.mask=uniform?15:0;
            status=patterned(v,parent,&outer,&inner,&center,side,width,c,dotted,uniform,same_shape,ink);
            if(uniform)return status;
        }else if(css_computed_keyword(s,p,"double") && width>=3){
            if(uniform && side!=VIEW_TOP)continue;
            ink.mask=uniform?15:0;
            Contour division;
            contour(node,radii,FIRST_STRIPE,&division);
            status=fill_band(v,parent,&outer,&division,side,c,ink);
            contour(node,radii,LAST_STRIPE,&division);
            if(status==ASTER_OK)status=fill_band(v,parent,&division,&inner,side,c,ink);
        }else{
            bool groove=css_computed_keyword(s,p,"groove"),ridge=css_computed_keyword(s,p,"ridge");
            bool inset=css_computed_keyword(s,p,"inset"),outset=css_computed_keyword(s,p,"outset");
            bool dark=(groove || inset)==(side==VIEW_TOP || side==VIEW_LEFT);
            bool shaded=groove || ridge || inset || outset;
            if(uniform){
                if(shaded){
                    if(side>VIEW_RIGHT)continue;
                    ink.mask=side==VIEW_TOP?9:6;
                }else{
                    if(side!=VIEW_TOP)continue;
                    ink.mask=15;
                }
            }
            AsterColor outer_color=shaded?view_bevel_color(c,dark):c;
            if(groove || ridge)contour(node,radii,BEVEL,&center);
            ink.shade=shaded?(dark?-1:1):0;
            status=fill_band(v,parent,&outer,groove || ridge?&center:&inner,side,outer_color,ink);
            if(status==ASTER_OK && (groove || ridge)){
                ink.shade=-ink.shade;
                status=fill_band(v,parent,&center,&inner,side,view_bevel_color(c,!dark),ink);
            }
        }
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
