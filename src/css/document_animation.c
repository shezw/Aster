/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "document_style_internal.h"
#include "keyframes.h"
#include "web_effect.h"
#include <math.h>
typedef struct AnimationRun {
    struct AnimationRun *next,*previous;
    CssKeyframeEffect *effect;
    const CssSheet *source; /* Borrowed only during this reconciliation/cascade. */
    uint32_t rule;
    bool custom_in_effect,web_cancelled;
    CssPlaybackToken *token;
    CssWebEffect *web;
    CssAnimationClock clock;
    CssAnimationTiming timing;
    CssAnimationSample sample;
    size_t length,index;
    uint64_t identity;
    char name[];
} AnimationRun;
struct CssNodeAnimations {
    AnimationRun *first;
    CssComputedValue base[CSS_MOTION_VALUE_COUNT];
    CssComputeEnvironment environment;
};
static const CssMotionList *list(const CssComputed *s,CssProperty p)
{return s && s->motion?s->motion->values[p-CSS_CORE_PROPERTY_COUNT]:NULL;}
static void assign(CssComputedValue *to,CssComputedValue value)
{css_transition_value_retain(&value);css_transition_value_release(to);*to=value;}
void css_document_animations_destroy(CssDocumentStyle *d,CssNodeAnimations *animations)
{
    if(!animations)return;
    while(animations->first){AnimationRun *r=animations->first;animations->first=r->next;
        css_playback_retire(&r->token,NAN);css_web_effect_release(r->web);css_keyframes_destroy(r->effect);aster_free(d->owner,r);}
    for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)css_transition_value_release(&animations->base[i]);
    aster_free(d->owner,animations);
}
static AsterStatus emit(CssDocumentStyle *d,NodeStyle *node,AnimationRun *r,const char *type,double elapsed)
{
    bool cancelled=!strcmp(type,"animationcancel");
    double local=!strcmp(type,"animationstart")?r->timing.delay:!strcmp(type,"animationend")?
        fmax(0,r->timing.delay+css_timing_active_duration(&r->timing)):r->timing.delay+elapsed;
    CssAnimationEventTime time=cancelled?(CssAnimationEventTime){0,NAN}:css_animation_clock_event(&r->clock,local);
    return css_document_animation_event(d,node,(AsterStringView){r->name,r->length},type,elapsed,time,r->index,r->identity);
}
static AsterStatus events(CssDocumentStyle *d,NodeStyle *node,AnimationRun *r,CssAnimationSample next)
{
    CssAnimationPhase old=r->sample.phase,phase=next.phase;
    double end=css_timing_active_duration(&r->timing),start=fmax(0,fmin(end,-r->timing.delay));
    AsterStatus status=ASTER_OK;
    if((old==CSS_PHASE_IDLE || old==CSS_PHASE_BEFORE) && phase>=CSS_PHASE_ACTIVE){
        status=emit(d,node,r,"animationstart",start);
        if(status==ASTER_OK && phase==CSS_PHASE_AFTER)status=emit(d,node,r,"animationend",end);
    }else if(old==CSS_PHASE_ACTIVE){
        if(phase==CSS_PHASE_BEFORE)status=emit(d,node,r,"animationend",start);
        else if(phase==CSS_PHASE_AFTER)status=emit(d,node,r,"animationend",end);
        else if(phase==CSS_PHASE_ACTIVE && next.iteration!=r->sample.iteration){
            double boundary=r->sample.iteration>next.iteration?next.iteration+1:next.iteration;
            status=emit(d,node,r,"animationiteration",boundary*r->timing.duration);}
    }else if(old==CSS_PHASE_AFTER && (phase==CSS_PHASE_ACTIVE || phase==CSS_PHASE_BEFORE)){
        status=emit(d,node,r,"animationstart",end);
        if(status==ASTER_OK && phase==CSS_PHASE_BEFORE)status=emit(d,node,r,"animationend",start);
    }
    if(status==ASTER_OK)r->sample=next;return status;
}
static bool matched(AnimationRun *fresh,AnimationRun *old)
{for(;fresh;fresh=fresh->next)if(fresh->previous==old)return true;return false;}
static AsterStatus cancel(CssDocumentStyle *d,NodeStyle *node,AnimationRun *old)
{
    if(old->web || old->web_cancelled || old->sample.phase==CSS_PHASE_IDLE || old->sample.phase==CSS_PHASE_AFTER)return ASTER_OK;
    CssAnimationTiming timing=old->timing;timing.fill=CSS_FILL_BOTH;
    CssAnimationSample sample=css_timing_sample(&timing,css_animation_clock_time(&old->clock,d->frame_ns));
    return emit(d,node,old,"animationcancel",sample.active_time);
}
typedef struct {AsterStringView name;const CssComputeEnvironment *env;CssSheet *sheet;uint32_t rule,order;const CssLayerBinding *layers;} FindFrames;
static AsterStatus find_frames(CssSheet *sheet,void *opaque)
{FindFrames *f=opaque;uint32_t rule;if(css_keyframes_find_layered(sheet,f->name,f->env,f->layers,&f->order,&rule)){f->sheet=sheet;f->rule=rule;}return ASTER_OK;}
static void find_sheet(CssDocumentStyle *d,AsterStringView name,const CssComputeEnvironment *env,int32_t context,CssSheet **sheet,uint32_t *rule)
{
    CssSource *first=NULL;
    if(context>0 && env->element && dom_shadow_root(env->element))
        first=env->element->shadow->styles?env->element->shadow->styles->first:NULL;
    else{
        const AsterNode *scope_node=env->element;
        for(int32_t depth=0;depth>context && scope_node;--depth){
            const AsterNode *root=scope_node;
            while(root && root->parent)root=root->parent;
            scope_node=dom_shadow_host(root);
        }
        first=scope_node?css_element_sources(d,scope_node):d->sheet_scope.first;
    }
    FindFrames result={.name=name,.env=env};
    for(CssSource *source=first;source;source=source->next){
        result.layers=source->layers;
        (void)css_sheet_visit(source->sheet,env,find_frames,&result);
    }
    *sheet=result.sheet;*rule=result.rule;
}
AsterStatus css_document_animations_reconcile(CssDocumentStyle *d,NodeStyle *node,CssNodeAnimations **slot,const CssComputeEnvironment *env)
{
    CssNodeAnimations *old=*slot,*fresh=NULL;AsterStatus status=ASTER_OK;CssComputed *style=node->computed;
    const CssMotionList *names=list(style,CSS_ANIMATION_NAME);
    /* Match the new list from the end; duplicate names consume old occurrences
     * from the end too. Compile new resources before transferring the clocks. */
    for(size_t i=node->rendered?css_motion_count(names):0;i>0 && status==ASTER_OK;--i){
        bool quoted;AsterStringView name=css_motion_name(names,CSS_ANIMATION_NAME,i-1,&quoted);
        if(!quoted && name.length==4 && !memcmp(name.data,"none",4))continue;
        CssSheet *sheet=NULL;uint32_t rule=0;
        find_sheet(d,name,env,style->animation_name_context,&sheet,&rule);
        if(!sheet)continue;
        if(!fresh){fresh=aster_allocate(d->owner,sizeof(*fresh));if(!fresh){status=ASTER_NOMEM;break;}
            *fresh=(CssNodeAnimations){.environment=*env};
            for(unsigned p=0;p<CSS_MOTION_VALUE_COUNT;++p){fresh->base[p]=style->values[css_motion_property(p)];css_transition_value_retain(&fresh->base[p]);}}
        if(name.length>SIZE_MAX-sizeof(AnimationRun)-1){status=ASTER_LIMIT;break;}
        AnimationRun *r=aster_allocate(d->owner,sizeof(*r)+name.length+1);if(!r){status=ASTER_NOMEM;break;}
        *r=(AnimationRun){.next=fresh->first,.length=name.length,.index=i-1,.source=sheet,.rule=rule,.clock={.anchor_ns=d->frame_ns,.running=true}};
        memcpy(r->name,name.data,name.length);r->name[name.length]=0;fresh->first=r;
        for(AnimationRun *candidate=old?old->first:NULL;candidate;candidate=candidate->next)
            if(!candidate->web && candidate->length==name.length && !memcmp(candidate->name,name.data,name.length) && !matched(r->next,candidate))r->previous=candidate;
        if(r->previous){r->clock=r->previous->clock;r->sample=r->previous->sample;r->identity=r->previous->identity;r->web_cancelled=r->previous->web_cancelled;}
        else if(d->animation_serial==UINT64_MAX){status=ASTER_LIMIT;break;}
        else r->identity=++d->animation_serial;
        r->timing=(CssAnimationTiming){
            .duration=css_motion_number(list(style,CSS_ANIMATION_DURATION),CSS_ANIMATION_DURATION,i-1),
            .delay=css_motion_number(list(style,CSS_ANIMATION_DELAY),CSS_ANIMATION_DELAY,i-1),
            .iterations=css_motion_number(list(style,CSS_ANIMATION_ITERATION_COUNT),CSS_ANIMATION_ITERATION_COUNT,i-1),
            .direction=(CssPlaybackDirection)css_motion_keyword(list(style,CSS_ANIMATION_DIRECTION),i-1),
            .fill=(CssFillMode)css_motion_keyword(list(style,CSS_ANIMATION_FILL_MODE),i-1)};
        css_animation_clock_running(&r->clock,d->frame_ns,css_motion_keyword(list(style,CSS_ANIMATION_PLAY_STATE),i-1)==0);
        status=css_keyframes_resolve(sheet,rule,style,node->style_parent?node->style_parent->computed:NULL,d->initial,env,
            css_motion_easing(list(style,CSS_ANIMATION_TIMING_FUNCTION),i-1),&r->effect);
    }
    if(d->web_effects && node->rendered){
        AnimationRun **tail=fresh?&fresh->first:NULL;
        while(tail && *tail)tail=&(*tail)->next;
        for(CssWebEffect *web=d->web_effects;web && status==ASTER_OK;web=web->next){
            if(web->target!=node->node || web->pseudo!=(int)node->pseudo || web->idle)continue;
            if(!fresh){
                fresh=aster_allocate(d->owner,sizeof(*fresh));
                if(!fresh){status=ASTER_NOMEM;break;}
                *fresh=(CssNodeAnimations){.environment=*env};tail=&fresh->first;
                for(unsigned p=0;p<CSS_MOTION_VALUE_COUNT;++p){
                    fresh->base[p]=style->values[css_motion_property(p)];css_transition_value_retain(&fresh->base[p]);
                }
            }
            AnimationRun *r=aster_allocate(d->owner,sizeof(*r));
            if(!r){status=ASTER_NOMEM;break;}
            *r=(AnimationRun){.web=web,.source=web->sheet,.rule=0};
            css_web_effect_retain(web);*tail=r;tail=&r->next;
            status=css_keyframes_resolve(web->sheet,0,style,node->style_parent?node->style_parent->computed:NULL,
                d->initial,env,(CssEasing){.kind=CSS_EASE_LINEAR},&r->effect);
        }
    }
    for(AnimationRun *r=old?old->first:NULL;r && status==ASTER_OK;r=r->next)
        if(!r->web && !matched(fresh?fresh->first:NULL,r)){
            status=cancel(d,node,r);if(status==ASTER_OK)css_document_animation_order(d,r->identity,r->index,true);
        }
    if(status!=ASTER_OK){css_document_animations_destroy(d,fresh);return status;}
    for(AnimationRun *r=fresh?fresh->first:NULL;r;r=r->next){
        if(r->web)continue;
        if(r->previous){r->token=r->previous->token;r->previous->token=NULL;}
        css_document_animation_order(d,r->identity,r->index,false);r->previous=NULL;
    }
    css_document_animations_destroy(d,old);*slot=fresh;return ASTER_OK;
}
AsterStatus css_document_animations_refresh(CssDocumentStyle *d,NodeStyle *node,const CssComputeEnvironment *env)
{
    CssNodeAnimations *a=node->motion?node->motion->animations:NULL;
    /* Preserve old controls/clock, but resolve definitions and relative units
     * in the new style context. Never reuse the previous borrowed sheet. */
    for(AnimationRun *r=a?a->first:NULL;r;r=r->next){
        CssSheet *sheet=NULL;uint32_t rule=0;
        if(r->web)sheet=r->web->sheet;
        else find_sheet(d,(AsterStringView){r->name,r->length},env,node->computed->animation_name_context,&sheet,&rule);
        CssKeyframeEffect *effect=NULL;AsterStatus status=ASTER_OK;
        if(sheet)status=css_keyframes_resolve(sheet,rule,node->computed,node->style_parent?node->style_parent->computed:NULL,
            d->initial,env,css_keyframes_easing(r->effect),&effect);
        if(status!=ASTER_OK)return status;
        css_keyframes_destroy(r->effect);r->effect=effect;r->source=sheet;r->rule=rule;
    }
    return ASTER_OK;
}
static CssAnimationSample sample_run(AnimationRun *run,uint64_t now)
{
    return run->web?css_web_effect_sample(run->web,now):
        css_timing_sample(&run->timing,css_animation_clock_time(&run->clock,now));
}
bool css_document_animations_custom_dirty(const CssNodeAnimations *a,uint64_t now)
{
    for(AnimationRun *r=a?a->first:NULL;r;r=r->next){
        if(r->web_cancelled || !css_keyframes_custom_count(r->effect))continue;
        CssAnimationSample sample=sample_run(r,now);
        if(sample.in_effect!=r->custom_in_effect || (sample.in_effect && css_keyframes_custom_changed(r->effect,sample.progress,sample.before)))return true;
    }
    return false;
}
AsterStatus css_document_animations_cascade(CssDocumentStyle *d,NodeStyle *node,CssNodeAnimations *a,const CssComputeEnvironment *env)
{
    bool offered=false;AsterStatus status=ASTER_OK;if(!a)return ASTER_OK;
    a->environment=*env;
    const CssComputed *parent=node->style_parent?node->style_parent->computed:NULL;
    for(AnimationRun *r=a->first;r && status==ASTER_OK;r=r->next){
        if(r->web_cancelled)continue;
        CssAnimationSample sample=sample_run(r,d->frame_ns);
        r->custom_in_effect=sample.in_effect;if(!sample.in_effect)continue;
        for(size_t i=0;i<css_keyframes_custom_count(r->effect) && status==ASTER_OK;++i){CssVariableInput input;
            if(css_keyframes_custom_input(r->effect,i,sample.progress,sample.before,parent,&input)){
                offered=true;status=css_cascade_animate_custom(d->cascade,&input);
            }
        }
    }
    if(!offered || status!=ASTER_OK)return status;
    CssCascadeResult *result=NULL;CssComputed *computed=NULL;
    status=css_cascade_resolve_in_direction(d->cascade,parent?parent->variables:NULL,css_computed_rtl(parent),&result);
    if(status==ASTER_OK)status=css_computed_create(d->owner,result,parent,d->initial,&a->environment,&computed);
    css_cascade_result_destroy(result);if(status!=ASTER_OK)return status;
    /* Animation control is resolved before effects, preventing self-feedback.
     * Descendants instead resolve controls against inherited taint-aware vars. */
    CssMotionStyle *motion=computed->motion;computed->motion=node->computed->motion;node->computed->motion=motion;
    css_computed_destroy(node->computed);node->computed=computed;
    for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)assign(&a->base[i],computed->values[css_motion_property(i)]);
    if(!node->style_parent){a->environment.root_font_size=computed->values[CSS_FONT_SIZE].data.number;a->environment.root_line_height=computed->used_line_height;}
    /* Custom values can alter font metrics and hence even plain em-based stops.
     * Recompile here at a discrete change, never on ordinary animation frames. */
    for(AnimationRun *r=a->first;r && status==ASTER_OK;r=r->next){CssKeyframeEffect *effect=NULL;
        if(!r->source)continue;
        status=css_keyframes_resolve(r->source,r->rule,computed,parent,d->initial,&a->environment,
            css_keyframes_easing(r->effect),&effect);
        if(status==ASTER_OK){css_keyframes_destroy(r->effect);r->effect=effect;}
    }
    return status;
}
bool css_document_animations_specified(const CssComputed *s)
{
    const CssMotionList *names=list(s,CSS_ANIMATION_NAME);
    for(size_t i=0;i<css_motion_count(names);++i){bool quoted;AsterStringView name=css_motion_name(names,CSS_ANIMATION_NAME,i,&quoted);
        if(quoted || name.length!=4 || memcmp(name.data,"none",4))return true;}
    return false;
}
bool css_document_animations_idle_static(const CssNodeAnimations *a,const CssComputed *s,uint64_t now)
{
    if(!a || !a->first || !s)return false;
    const CssMotionList *names=list(s,CSS_ANIMATION_NAME);
    size_t count=css_motion_count(names);
    const AnimationRun *r=a->first;
    for(size_t i=0;i<count;++i){
        bool quoted;AsterStringView name=css_motion_name(names,CSS_ANIMATION_NAME,i,&quoted);
        if(!quoted && name.length==4 && !memcmp(name.data,"none",4))continue;
        if(!r || r->index!=i || r->length!=name.length || memcmp(r->name,name.data,name.length))return false;
        if(css_keyframes_custom_count(r->effect))return false;
        if(css_timing_sample(&r->timing,css_animation_clock_time(&r->clock,now)).in_effect)return false;
        if(r->clock.running!=(css_motion_keyword(list(s,CSS_ANIMATION_PLAY_STATE),i)==0))return false;
        if(r->timing.duration!=css_motion_number(list(s,CSS_ANIMATION_DURATION),CSS_ANIMATION_DURATION,i) ||
           r->timing.delay!=css_motion_number(list(s,CSS_ANIMATION_DELAY),CSS_ANIMATION_DELAY,i) ||
           r->timing.iterations!=css_motion_number(list(s,CSS_ANIMATION_ITERATION_COUNT),CSS_ANIMATION_ITERATION_COUNT,i) ||
           r->timing.direction!=(CssPlaybackDirection)css_motion_keyword(list(s,CSS_ANIMATION_DIRECTION),i) ||
           r->timing.fill!=(CssFillMode)css_motion_keyword(list(s,CSS_ANIMATION_FILL_MODE),i))return false;
        r=r->next;
    }
    return r==NULL;
}
CssMotionMask css_document_animations_mask(const CssNodeAnimations *a,uint64_t now)
{
    CssMotionMask mask=0;
    for(AnimationRun *r=a?a->first:NULL;r;r=r->next)
        if(!r->web_cancelled && sample_run(r,now).in_effect)mask|=css_keyframes_properties(r->effect);
    return mask;
}
void css_document_animations_restore(CssNodeAnimations *a,CssComputed *s)
{if(a)for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)assign(&css_computed_mutable_values(s)[css_motion_property(i)],a->base[i]);}
AsterStatus css_document_animations_prepare(CssDocumentStyle *d,NodeStyle *node,CssNodeAnimations *a,bool *ticking)
{
    *ticking=false;if(!a)return ASTER_OK;
    AsterStatus status=ASTER_OK;
    for(AnimationRun *r=a->first;r && status==ASTER_OK;r=r->next){
        if(r->web_cancelled)continue;
        CssAnimationSample sample=sample_run(r,d->frame_ns);
        if(r->web){
            r->sample=sample;
            *ticking|=!r->web->inactive_timeline && r->web->clock.running && r->web->rate!=0 && !css_web_effect_finished(r->web,d->frame_ns);
        }else{status=events(d,node,r,sample);*ticking|=r->clock.running && sample.phase!=CSS_PHASE_AFTER;}
        if(status==ASTER_OK && sample.in_effect && r->effect)status=css_keyframes_prepare_computed(r->effect,node->computed,
            node->style_parent?node->style_parent->computed:NULL,d->initial,&a->environment,sample.progress,sample.before);
    }
    return status;
}
AsterStatus css_document_animations_sample(CssNodeAnimations *a,CssComputed *style,unsigned slot,double width,double height)
{
    CssMotionMask bit=(CssMotionMask)(1u<<slot);if(!a || (style->animation_important&bit))return ASTER_OK;
    AsterStatus status=css_computed_make_writable(style);if(status!=ASTER_OK)return status;
    CssComputedValue *target=&css_computed_mutable_values(style)[css_motion_property(slot)];
    for(AnimationRun *r=a->first;r && status==ASTER_OK;r=r->next){
        if(!r->sample.in_effect || !(css_keyframes_properties(r->effect)&bit))continue;
        CssComputedValue value={0};status=css_keyframes_sample_at(r->effect,slot,r->sample.progress,r->sample.before,
            target,&style->values[CSS_COLOR],width,height,&value);
        if(status==ASTER_OK){assign(target,value);style->animation_active|=bit;style->animation_effective_currentcolor&=(CssMotionMask)~bit;}
        css_transition_value_release(&value);
    }
    return status;
}

AsterStatus css_keyframe_playback_visit(NodeStyle *node,uint64_t now,const CssPlaybackKey *match,CssPlaybackVisit visit,void *context)
{
    CssNodeAnimations *animations=node->motion?node->motion->animations:NULL;
    for(AnimationRun *run=animations?animations->first:NULL;run;run=run->next){
        if(run->web || run->web_cancelled || (match && match->generation!=run->identity))continue;
        double local=css_animation_clock_time(&run->clock,now);
        double end=fmax(0,run->timing.delay+css_timing_active_duration(&run->timing));
        CssAnimationSample sample=css_timing_sample(&run->timing,local);
        bool relevant=sample.in_effect || sample.phase!=CSS_PHASE_AFTER;
        if(!match && !relevant)continue;
        CssPlaybackView row={
            .key={node->node,node->pseudo,CSS_UNKNOWN_PROPERTY,run->identity},
            .token_slot=&run->token,.name={run->name,run->length},.current_ms=fmin(local,end)/1e6,.end_ms=end/1e6,
            .paused=!run->clock.running,.finished=local>=end,.relevant=relevant
        };
        AsterStatus status=visit(&row,context);
        if(status!=ASTER_OK || match)return status;
    }
    return match?ASTER_NOT_FOUND:ASTER_OK;
}

AsterStatus css_keyframe_playback_cancel(CssDocumentStyle *d,NodeStyle *node,uint64_t generation)
{
    CssNodeAnimations *animations=node->motion?node->motion->animations:NULL;
    for(AnimationRun *run=animations?animations->first:NULL;run;run=run->next){
        if(run->identity!=generation || run->web_cancelled)continue;
        AsterStatus status=cancel(d,node,run);
        if(status!=ASTER_OK)return status;
        css_playback_retire(&run->token,NAN);
        run->web_cancelled=true;
        run->sample=(CssAnimationSample){.phase=CSS_PHASE_IDLE};
        if(run->custom_in_effect){run->custom_in_effect=false;d->animation_dirty=true;d->custom_animation_dirty=true;}
        return ASTER_OK;
    }
    return ASTER_NOT_FOUND;
}
