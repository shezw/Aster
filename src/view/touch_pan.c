/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "touch_pan.h"
#include "scroll_physics.h"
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

static void record_pan_sample(AsterView *view, ViewPan *pan, float x, float y, uint64_t ts)
{
    uint64_t t = ts ? ts : aster_render_now_ns(view->owner);
    pan->samples[pan->sample_head] = (ViewPanSample){ .x = (double)x, .y = (double)y, .time_ns = t };
    pan->sample_head = (pan->sample_head + 1u) % VIEW_PAN_SAMPLES;
    if (pan->sample_count < VIEW_PAN_SAMPLES) ++pan->sample_count;
}

static void compute_pan_velocity(AsterView *view, const ViewPan *pan, double *out_vx, double *out_vy)
{
    *out_vx = 0.0;
    *out_vy = 0.0;
    if (pan->sample_count < 2u) return;
    unsigned latest = (pan->sample_head + VIEW_PAN_SAMPLES - 1u) % VIEW_PAN_SAMPLES;
    const ViewPanSample *end = &pan->samples[latest];
    uint64_t now = aster_render_now_ns(view->owner);
    /* Ignore stale gesture if finger paused > 120ms before lifting. */
    if (now > end->time_ns && (now - end->time_ns) > UINT64_C(120000000)) return;
    const ViewPanSample *first = end;
    for (unsigned k = 1u; k < pan->sample_count; ++k) {
        unsigned idx = (latest + VIEW_PAN_SAMPLES - k) % VIEW_PAN_SAMPLES;
        const ViewPanSample *s = &pan->samples[idx];
        if (end->time_ns >= s->time_ns && (end->time_ns - s->time_ns) <= UINT64_C(100000000))
            first = s;
        else
            break;
    }
    if (first == end || end->time_ns <= first->time_ns) return;
    uint64_t dt_ns = end->time_ns - first->time_ns;
    /* Require >= 12ms gesture span so 1ms-step synthetic tests don't spuriously fling,
     * while all real 60-120Hz touch swipes (16ms-100ms window) fling smoothly. */
    if (dt_ns < UINT64_C(12000000)) return;
    double dt_s = (double)dt_ns / 1e9;
    /* Dragging finger up (negative dy) scrolls content forward (positive scroll velocity). */
    double vx = (first->x - end->x) / dt_s;
    double vy = (first->y - end->y) / dt_s;
    const double cap = 6000.0;
    if (vx > cap) vx = cap;
    if (vx < -cap) vx = -cap;
    if (vy > cap) vy = cap;
    if (vy < -cap) vy = -cap;
    *out_vx = vx;
    *out_vy = vy;
}

void view_pan_finish(AsterView *view,ViewPan *pan,bool notify)
{
    clear_constraints(view,pan);
    bool defer_end = false;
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
        if (notify && pan->container) {
            uint32_t idx = (pan->container == view->document->root) ? 0u : UINT32_MAX;
            if (idx == UINT32_MAX) {
                for (uint32_t i = 1; i < view->count; ++i)
                    if (view_node_real(&view->nodes[i]) && view->nodes[i].node == pan->container) { idx = i; break; }
            }
            if (idx != UINT32_MAX) {
                double vx = 0.0, vy = 0.0;
                compute_pan_velocity(view, pan, &vx, &vy);
                (void)view_scroll_pan_release(view, idx, pan->axis, vx, vy, &defer_end);
                if (defer_end) notify = false;
            }
        }
    }
    view_scroll_release_end(view,&pan->end,notify && pan->moved);
    view_node_assign(&pan->container,NULL);
    pan->armed=false;
    pan->moved=false;
    pan->sample_head=0;
    pan->sample_count=0;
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
    record_pan_sample(view, pan, input->x, input->y, input->timestamp_ns);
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
        record_pan_sample(view, pan, input->x, input->y, input->timestamp_ns);
    }
    return status;
}
