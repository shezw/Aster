/* Aster | CSS box outlines | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "control.h"
#include "ui_theme.h"
#include <math.h>

double view_outline_width(const ViewNode *node)
{
    if(!node->style || !node->style->values[CSS_OUTLINE_STYLE].keyword)return 0;
    return css_computed_length(node->style,CSS_OUTLINE_WIDTH,0,0);
}

static double outline_offset(const ViewNode *node,double width)
{
    return css_computed_keyword(node->style,CSS_OUTLINE_OFFSET,"inset") ? -width :
        css_computed_length(node->style,CSS_OUTLINE_OFFSET,0,0);
}

AsterRect view_outline_bounds(const ViewNode *node,AsterRect box)
{
    double width=view_outline_width(node);
    if(width<=0)return box;
    double offset=outline_offset(node,width);
    double x=fmax(0,width+fmax(offset,-box.width*.5));
    double y=fmax(0,width+fmax(offset,-box.height*.5));
    return (AsterRect){box.x-x,box.y-y,box.width+2*x,box.height+2*y};
}

/* Outset the border curve independently on both axes. Large negative offsets
 * collapse the inner edge to the centre, leaving the outer ring visible. */
static size_t contour(const ViewNode *node,AsterRect rect,double dx,double dy,AsterPathCommand *commands)
{
    double width=rect.width+2*dx,height=rect.height+2*dy;
    if(width<=0 || height<=0)return 0;
    double radii[4][2];
    view_corner_radii(node,radii);
    if(view_choice_native(node) && !radii[0][0] && !radii[0][1] && !radii[1][0] && !radii[1][1] &&
       !radii[2][0] && !radii[2][1] && !radii[3][0] && !radii[3][1]){
        double r=view_choice_native_radius(node,rect.width,rect.height);
        for(unsigned i=0;i<4;++i)radii[i][0]=radii[i][1]=r;
    }
    for(unsigned i=0;i<4;++i){
        if(radii[i][0]<=0 || radii[i][1]<=0){radii[i][0]=radii[i][1]=0;continue;}
        radii[i][0]=fmax(0,radii[i][0]+dx);
        radii[i][1]=fmax(0,radii[i][1]+dy);
    }
    double horizontal=fmax(radii[0][0]+radii[1][0],radii[3][0]+radii[2][0]);
    double vertical=fmax(radii[0][1]+radii[3][1],radii[1][1]+radii[2][1]);
    double scale=fmin(horizontal>width?width/horizontal:1,vertical>height?height/vertical:1);
    if(scale<1)for(unsigned i=0;i<4;++i){radii[i][0]*=scale;radii[i][1]*=scale;}
    return view_round_rect(commands,rect.x-dx,rect.y-dy,width,height,radii);
}

/* Intersect the two bevel faces with the same rounded band. Its diagonal
 * runs from the upper-right corner to the lower-left, joining left and top. */
static AsterStatus bevel(AsterView *v,const ViewNode *node,AsterDrawNode *parent,AsterRect rect,
    double dx,double dy,double band,AsterColor base,bool inset)
{
    AsterPathCommand ring[20];
    size_t count=contour(node,rect,dx+band,dy+band,ring);
    count+=contour(node,rect,dx,dy,ring+count);
    if(!count)return ASTER_OK;
    AsterPath *path=NULL;AsterDrawNode *group=NULL;
    AsterStatus status=aster_path_create(v->graphics,&path);
    if(status==ASTER_OK)status=aster_path_set(path,ring,count);
    if(status==ASTER_OK)status=aster_draw_group(v->graphics,&group);
    if(status==ASTER_OK)status=aster_draw_append(parent,group);
    if(status==ASTER_OK)status=aster_draw_clip(group,path,ASTER_FILL_EVENODD);
    float l=rect.x-dx-band,t=rect.y-dy-band,r=rect.x+rect.width+dx+band,b=rect.y+rect.height+dy+band;
    /* The interface uses conventionally shaded sides even for pure black
     * or white ink; keep alpha unchanged through both faces. */
    AsterColor dark=view_bevel_color(base,true),light=view_bevel_color(base,false);
    for(unsigned face=0;face<2 && status==ASTER_OK;++face){
        AsterPathCommand sides[]={{ASTER_MOVE,{r,t}},{ASTER_LINE,{face?r:l,face?b:t}},
            {ASTER_LINE,{l,b}},{ASTER_LINE,{l+band,b-band}},{ASTER_LINE,{r-band,t+band}},{ASTER_CLOSE,{0}}};
        AsterDrawNode *draw=NULL;
        AsterPathStyle paint={.fill={.kind=ASTER_BRUSH_SOLID,.color=(inset!=(face!=0))?dark:light}};
        status=aster_path_create(v->graphics,&path);
        if(status==ASTER_OK)status=aster_path_set(path,sides,6);
        if(status==ASTER_OK)status=aster_draw_path(v->graphics,path,&paint,&draw);
        if(status==ASTER_OK)status=aster_draw_append(group,draw);
    }
    return status;
}

static AsterStatus fragment(AsterView *v,uint32_t index,AsterDrawNode *parent,AsterRect rect)
{
    const ViewNode *node=&v->nodes[index];
    const CssComputed *s=node->style;
    double width=view_outline_width(node),offset=outline_offset(node,width);
    double dx=fmax(offset,-rect.width*.5),dy=fmax(offset,-rect.height*.5);
    CssProperty property=s->values[CSS_OUTLINE_COLOR].kind==CSS_COMPUTED_CURRENT_COLOR?CSS_COLOR:CSS_OUTLINE_COLOR;
    bool accent=s->values[property].kind==CSS_COMPUTED_KEYWORD;
    AsterBrush brush={.kind=ASTER_BRUSH_SOLID,.color=accent?aster_ui_theme_for_node(v,node)->primary:view_paint_color(s,property)};
    if(!brush.color.a && !view_paint_color_active(s,property))return ASTER_OK;
    AsterPathCommand commands[40];
    size_t count;
    bool dotted=css_computed_keyword(s,CSS_OUTLINE_STYLE,"dotted");
    bool dashed=css_computed_keyword(s,CSS_OUTLINE_STYLE,"dashed");
    bool groove=css_computed_keyword(s,CSS_OUTLINE_STYLE,"groove"),ridge=css_computed_keyword(s,CSS_OUTLINE_STYLE,"ridge");
    bool inset=css_computed_keyword(s,CSS_OUTLINE_STYLE,"inset"),outset=css_computed_keyword(s,CSS_OUTLINE_STYLE,"outset");
    if(inset || outset || groove || ridge){
        if(view_paint_color_active(s,property))v->animated_outline_stroke=true;
        double half=(groove || ridge)?floor(width*.5):0;
        AsterStatus status=bevel(v,node,parent,rect,dx+half,dy+half,width-half,brush.color,inset || groove);
        if(status==ASTER_OK && half>0)status=bevel(v,node,parent,rect,dx,dy,half,brush.color,ridge);
        return status;
    }
    double lengths[]={dotted?0:3*width,dotted?2*width:3*width};
    AsterStrokeDash dash={.lengths=lengths,.count=2};
    AsterPathStyle style={.fill=brush,.rule=ASTER_FILL_EVENODD};
    if(dashed || dotted){
        count=contour(node,rect,dx+width*.5,dy+width*.5,commands);
        style=(AsterPathStyle){.stroke=brush,.stroke_width=(float)width,.dash=&dash,
            .cap=dotted?ASTER_CAP_ROUND:ASTER_CAP_BUTT,.join=ASTER_JOIN_MITER,.miter_limit=4};
        if(view_paint_color_active(s,property))v->animated_outline_stroke=true;
    }else{
        count=contour(node,rect,dx+width,dy+width,commands);
        if(width>=3 && css_computed_keyword(s,CSS_OUTLINE_STYLE,"double")){
            double band=round(width/3);
            count+=contour(node,rect,dx+width-band,dy+width-band,commands+count);
            count+=contour(node,rect,dx+band,dy+band,commands+count);
        }
        count+=contour(node,rect,dx,dy,commands+count);
    }
    if(!count)return ASTER_OK;
    AsterPath *path=NULL;AsterDrawNode *draw=NULL;
    AsterStatus status=aster_path_create(v->graphics,&path);
    if(status==ASTER_OK)status=aster_path_set(path,commands,count);
    if(status==ASTER_OK)status=aster_draw_path(v->graphics,path,&style,&draw);
    if(status==ASTER_OK)status=aster_draw_append(parent,draw);
    if(status==ASTER_OK && !dashed && !dotted)
        status=view_paint_bind_fill(v,draw,index,property,0);
    return status;
}

AsterStatus view_outline_paint(AsterView *v,uint32_t index,AsterDrawNode *parent)
{
    const ViewNode *node=&v->nodes[index];
    if(node->kind!=VIEW_INLINE)
        return fragment(v,index,parent,(AsterRect){node->x,node->y,view_box_border_width(&node->box),view_box_border_height(&node->box)});
    for(uint32_t f=node->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next){
        if(!v->fragments[f].line)continue;
        AsterStatus status=fragment(v,index,parent,v->fragments[f].rect);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
