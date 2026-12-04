/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "touch_pan.h"
#include <math.h>

/* Each directional touch-action is expressed in that element's local axes.
 * A normal auto/none tree needs no constraint allocations. */
struct ViewPanConstraint {
    ViewPanConstraint *next;
    double a,b,c,d;
    bool vertical;
};

static void clear_constraints(AsterView *view,ViewPan *pan)
{
    while (pan->constraints) {
        ViewPanConstraint *rule=pan->constraints;
        pan->constraints=rule->next;
        aster_free(view->owner,rule);
    }
}

void view_pan_finish(AsterView *view,ViewPan *pan,bool notify)
{
    clear_constraints(view,pan);
    if (notify && pan->moved) {
        /* A script can start smooth scrolling while the finger is down. In
         * that case the animation delivers the single end event. */
        for (ViewScroll *scroll=view->scrolls;scroll;scroll=scroll->next) {
            if (scroll->node==pan->container && scroll->motion) {
                scroll->motion->moved=true;
                scroll->motion->gesture_end=true;
                notify=false;
                break;
            }
        }
    }
    view_scroll_release_end(view,&pan->end,notify && pan->moved);
    view_node_assign(&pan->container,NULL);
    pan->armed=false;
    pan->moved=false;
}

static bool pan_rule(const CssComputed *style,bool *vertical)
{
    *vertical=css_computed_keyword(style,CSS_TOUCH_ACTION,"pan-y");
    return *vertical || css_computed_keyword(style,CSS_TOUCH_ACTION,"pan-x");
}

static AsterStatus add_rule(AsterView *view,ViewPan *pan,CssAffine to_screen,bool vertical)
{
    CssAffine matrix;
    if (!css_affine_inverse(to_screen,&matrix)) {pan->armed=false;return ASTER_OK;}
    ViewPanConstraint *rule=aster_allocate(view->owner,sizeof(*rule));
    if (!rule) return ASTER_NOMEM;
    *rule=(ViewPanConstraint){pan->constraints,matrix.a,matrix.b,matrix.c,matrix.d,vertical};
    pan->constraints=rule;
    return ASTER_OK;
}

AsterStatus view_pan_prepare(AsterView *view,ViewPan *pan,AsterNode *hit,const AsterInput *input)
{
    view_pan_finish(view,pan,false);
    *pan=(ViewPan){.start_x=input->x,.start_y=input->y,.last_x=input->x,.last_y=input->y};
    uint32_t index=view_scroll_hit_box(view,hit);
    if (index==UINT32_MAX) return ASTER_OK;
    pan->armed=true;
#if SVG_ENABLE
    /* Inner SVG shapes participate in hit testing but share the outer SVG's
     * CSS box. Their directional policy follows their own screen CTM. */
    for (AsterNode *node=hit; node && node!=view->nodes[index].node && node->ns==ASTER_NS_SVG; node=node->parent) {
        const CssComputed *style=NULL;
        AsterStatus status=css_document_style_get(view->styles,node,&style);
        if (status!=ASTER_OK) return status;
        if (css_computed_keyword(style,CSS_TOUCH_ACTION,"none")) {pan->armed=false;return ASTER_OK;}
        bool vertical;
        if (pan_rule(style,&vertical)) {
            double m[6];
            status=view_svg_query(view,node,2,m);
            if (status==ASTER_NOT_FOUND) {pan->armed=false;return ASTER_OK;}
            if (status!=ASTER_OK) return status;
            status=add_rule(view,pan,(CssAffine){m[0],m[1],m[2],m[3],m[4],m[5]},vertical);
            if (status!=ASTER_OK || !pan->armed) return status;
        }
    }
#endif
    for (uint32_t i=index; i && i!=UINT32_MAX; i=view->nodes[i].parent) {
        const ViewNode *box=&view->nodes[i];
        if (!view_node_real(box) || box->kind==VIEW_INLINE || !box->style) continue;
        if (css_computed_keyword(box->style,CSS_TOUCH_ACTION,"none")) {pan->armed=false;return ASTER_OK;}
        bool vertical;
        if (pan_rule(box->style,&vertical)) {
            AsterStatus status=add_rule(view,pan,view_client_matrix(view,i),vertical);
            if (status!=ASTER_OK || !pan->armed) return status;
        }
        /* Hidden overflow also establishes a scroll container. Clipped or
         * visible overflow alone does not terminate the touch-action walk. */
        bool x=view_clips(view,i,0) && !css_computed_keyword(box->style,CSS_OVERFLOW_X,"clip") && !css_computed_keyword(box->style,CSS_OVERFLOW_X,"visible");
        bool y=view_clips(view,i,1) && !css_computed_keyword(box->style,CSS_OVERFLOW_Y,"clip") && !css_computed_keyword(box->style,CSS_OVERFLOW_Y,"visible");
        if (x || y) break;
    }
    return ASTER_OK;
}

AsterNode *view_pan_choose(AsterView *view,ViewPan *pan,AsterNode *hit,const AsterInput *input)
{
    if (!pan->armed || !hit) return NULL;
    double dx=(double)pan->start_x-input->x,dy=(double)pan->start_y-input->y;
    if (dx*dx+dy*dy<64) return NULL;
    for (ViewPanConstraint *rule=pan->constraints; rule; rule=rule->next) {
        double x=fabs(rule->a*dx+rule->c*dy),y=fabs(rule->b*dx+rule->d*dy);
        if (rule->vertical ? y<x : x<y) {
            clear_constraints(view,pan);
            pan->armed=false;
            return NULL;
        }
    }
    return view_pan_container(view,hit,dx,dy,&pan->axis);
}

AsterStatus view_pan_drag(AsterView *view,ViewPan *pan,const AsterInput *input)
{
    if (!pan->container) return ASTER_OK;
    clear_constraints(view,pan);
    AsterStatus status=view_scroll_hold_end(view,pan->container,&pan->end);
    bool moved=false;
    if (status==ASTER_OK)
        status=view_pan_scroll(view,pan->container,pan->axis,(double)pan->last_x-input->x,(double)pan->last_y-input->y,&moved);
    if (status==ASTER_OK || moved) {
        pan->last_x=input->x;
        pan->last_y=input->y;
        pan->moved|=moved;
    }
    return status;
}
