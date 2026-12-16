/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "keyframes.h"
#include "interpolation.h"
#include "transition.h"
#include "media.h"
#include <math.h>
typedef struct { double offset;uint32_t rule,easing,group; } FrameIndex;
typedef struct { double offset;CssComputedValue value;uint32_t easing;bool inherited; } Stop;
typedef struct { Stop *stops;size_t count,capacity; } Track;
typedef struct { double offset;const CssDeclaration *declaration;uint32_t easing,group; } VariableStop;
typedef struct {
    AsterStringView name;
    VariableStop *stops;
    size_t count,capacity;
    const VariableStop *selected;
} VariableTrack;
typedef struct {
    CssSheet *sheet;
    FrameIndex *index;
    size_t count;
    VariableTrack *tracks;
    size_t track_count,track_capacity;
    CssVariables *base,*parent,*sampled;
    bool prepared,external;
} Dependencies;
struct CssKeyframeEffect {
    Aster *owner;
    Track tracks[CSS_MOTION_VALUE_COUNT];
    CssEasing fallback,*easings;
    size_t easing_count,easing_capacity;
    CssTransformList *live[2]; /* transform and individual translate sample independently */
    CssMotionMask properties;
    Dependencies *dependencies;
};
static CssRange trim(const CssSyntax *s,CssRange r)
{r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE)--r.end;return r;}
static bool name(const CssSyntax *s,CssRange r,AsterStringView *out)
{
    r=trim(s,r);if(r.end!=r.begin+1)return false;const CssToken *t=&s->tokens[r.begin];
    if(t->kind!=CSS_STRING && (t->kind!=CSS_IDENT || css_wide(s,r)!=CSS_WIDE_NONE ||
        css_equal(s,t->text,"none",true) || css_equal(s,t->text,"default",true)))return false;
    *out=css_text(s,t->text);return true;
}
bool css_keyframes_find_layered(CssSheet *sheet,AsterStringView wanted,const CssComputeEnvironment *env,
    const CssLayerBinding *layers,uint32_t *order,uint32_t *out)
{
    if(!sheet || !env || !out || (!wanted.data && wanted.length))return false;
    css_sheet_evaluate_conditions(sheet,env);
    bool found=false;
    for(uint32_t i=0;i<sheet->rule_count;++i){const CssRule *r=&sheet->rules[i];AsterStringView n;
        if(r->kind!=CSS_KEYFRAMES_RULE || r->excluded_by_group || !name(&sheet->syntax,r->prelude,&n) ||
            n.length!=wanted.length || (n.length && memcmp(n.data,wanted.data,n.length)))continue;
        uint32_t rank=css_layer_order(layers,sheet,css_rule_enclosing_layer(sheet,r));
        if(rank>=*order){*order=rank;*out=i;found=true;}
    }
    return found;
}
bool css_keyframes_find(CssSheet *sheet,AsterStringView name,const CssComputeEnvironment *env,uint32_t *rule)
{
    uint32_t order=0;
    return css_keyframes_find_layered(sheet,name,env,NULL,&order,rule);
}
/* Parse twice: validate the entire selector list before reserving/writing any
 * offsets, so one invalid component discards that entire keyframe rule. */
static size_t offsets(const CssSyntax *s,CssRange r,FrameIndex *out,uint32_t rule)
{
    r=trim(s,r);size_t count=0;uint32_t at=r.begin;
    while(at<r.end){const CssToken *t=&s->tokens[at];double offset;
        if(t->kind==CSS_PERCENTAGE && isfinite(t->number) && t->number>=0 && t->number<=100)offset=t->number/100;
        else if(t->kind==CSS_IDENT && css_equal(s,t->text,"from",true))offset=0;
        else if(t->kind==CSS_IDENT && css_equal(s,t->text,"to",true))offset=1;
        else return 0;
        if(out)out[count]=(FrameIndex){.offset=offset,.rule=rule};++count;at=css_space(s,at+1,r.end);
        if(at==r.end)return count;
        if(s->tokens[at].kind!=CSS_COMMA)return 0;
        at=css_space(s,at+1,r.end);if(at==r.end)return 0;
    }
    return 0;
}
static bool less(FrameIndex a,FrameIndex b)
{return a.offset<b.offset || (a.offset==b.offset && (a.group<b.group || (a.group==b.group && a.rule<b.rule)));}
static void sift(FrameIndex *a,size_t root,size_t count)
{
    for(;;){if(root>=count/2)return;size_t child=root*2+1;
        if(child+1<count && less(a[child],a[child+1]))++child;
        if(!less(a[root],a[child]))return;FrameIndex swap=a[root];a[root]=a[child];a[child]=swap;root=child;}
}
static void sort(FrameIndex *a,size_t count)
{
    for(size_t i=count/2;i>0;--i)sift(a,i-1,count);
    for(size_t i=count;i>1;--i){FrameIndex swap=a[0];a[0]=a[i-1];a[i-1]=swap;sift(a,0,i-1);}
}
static AsterStatus grow(Aster *a,void **data,size_t *capacity,size_t size)
{
    size_t next=*capacity?*capacity*2:2;
    if(next<*capacity || next>UINT32_MAX || next>SIZE_MAX/size)return ASTER_LIMIT;
    void *p=aster_reallocate(a,*data,next*size);if(!p)return ASTER_NOMEM;*data=p;*capacity=next;return ASTER_OK;
}
static bool same_easing(const CssEasing *a,const CssEasing *b)
{
    if(a->kind!=b->kind)return false;
    if(a->kind==CSS_EASE_STEPS)return a->position==b->position && a->data.steps==b->data.steps;
    if(a->kind==CSS_EASE_BEZIER)for(unsigned i=0;i<4;++i)if(a->data.bezier[i]!=b->data.bezier[i])return false;
    return true;
}
static AsterStatus easing_id(CssKeyframeEffect *effect,CssEasing easing,uint32_t *out)
{
    if(same_easing(&easing,&effect->fallback)){*out=0;return ASTER_OK;}
    for(size_t i=0;i<effect->easing_count;++i)if(same_easing(&effect->easings[i],&easing)){*out=(uint32_t)i+1;return ASTER_OK;}
    if(effect->easing_count==effect->easing_capacity){void *p=effect->easings;
        AsterStatus status=grow(effect->owner,&p,&effect->easing_capacity,sizeof(*effect->easings));if(status!=ASTER_OK)return status;effect->easings=p;}
    effect->easings[effect->easing_count++]=easing;*out=(uint32_t)effect->easing_count;return ASTER_OK;
}
static AsterStatus append(CssKeyframeEffect *effect,unsigned slot,double offset,CssComputedValue *value,uint32_t easing,bool inherited)
{
    Track *track=&effect->tracks[slot];
    if(track->count==track->capacity){void *p=track->stops;
        AsterStatus status=grow(effect->owner,&p,&track->capacity,sizeof(*track->stops));if(status!=ASTER_OK)return status;track->stops=p;}
    track->stops[track->count++]=(Stop){offset,*value,easing,inherited};*value=(CssComputedValue){0};effect->properties|=(CssMotionMask)(1u<<slot);return ASTER_OK;
}
static void dependencies_destroy(Aster *a,Dependencies *d)
{
    if(!d)return;
    for(size_t i=0;i<d->track_count;++i)aster_free(a,d->tracks[i].stops);
    css_variables_release(d->base);css_variables_release(d->parent);css_variables_release(d->sampled);
    css_sheet_destroy(d->sheet);aster_free(a,d->index);aster_free(a,d->tracks);aster_free(a,d);
}
void css_keyframes_destroy(CssKeyframeEffect *effect)
{
    if(!effect)return;
    for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i){Track *track=&effect->tracks[i];
        for(size_t j=0;j<track->count;++j)css_transition_value_release(&track->stops[j].value);
        aster_free(effect->owner,track->stops);}
    dependencies_destroy(effect->owner,effect->dependencies);
    css_transform_release(effect->live[0]);css_transform_release(effect->live[1]);aster_free(effect->owner,effect->easings);aster_free(effect->owner,effect);
}
CssMotionMask css_keyframes_properties(const CssKeyframeEffect *effect){return effect?effect->properties:0;}
CssEasing css_keyframes_easing(const CssKeyframeEffect *effect){return effect?effect->fallback:(CssEasing){0};}
static AsterStatus apply_frame(CssCascade *cascade,const CssSheet *sheet,uint32_t rule,bool custom)
{
    const CssRule *frame=&sheet->rules[rule];AsterStatus status=ASTER_OK;
    for(uint32_t k=0;k<frame->declaration_count && status==ASTER_OK;++k){const CssDeclaration *d=&sheet->declarations[frame->first_declaration+k];
        if(!d->important && (custom || css_property_find(css_text(&sheet->syntax,d->name))!=CSS_CUSTOM_PROPERTY))status=css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,d,1,0,false);}
    return status;
}
static AsterStatus dependencies_build(CssKeyframeEffect *effect,CssSheet *sheet,const FrameIndex *index,size_t count)
{
    Dependencies *d=NULL;AsterStatus status=ASTER_OK;
    for(size_t i=0;i<count && status==ASTER_OK;++i){const CssRule *r=&sheet->rules[index[i].rule];
        for(uint32_t k=0;k<r->declaration_count && status==ASTER_OK;++k){const CssDeclaration *declaration=&sheet->declarations[r->first_declaration+k];
            if(declaration->important)continue;
            AsterStringView key=css_text(&sheet->syntax,declaration->name);
            bool custom=css_property_find(key)==CSS_CUSTOM_PROPERTY,variables=false;
            if(!css_variable_value(&sheet->syntax,declaration->value,&variables) || (!custom && !variables))continue;
            if(!d){d=aster_allocate(effect->owner,sizeof(*d));if(!d)return ASTER_NOMEM;
                *d=(Dependencies){.sheet=sheet};css_sheet_retain(sheet);effect->dependencies=d;}
            if(!custom)continue;
            size_t at=0;while(at<d->track_count && (d->tracks[at].name.length!=key.length || memcmp(d->tracks[at].name.data,key.data,key.length)))++at;
            if(at==d->track_count){
                if(at==d->track_capacity){void *p=d->tracks;status=grow(effect->owner,&p,&d->track_capacity,sizeof(*d->tracks));if(status!=ASTER_OK)break;d->tracks=p;}
                d->tracks[d->track_count++]=(VariableTrack){.name=key};}
            VariableTrack *track=&d->tracks[at];VariableStop stop={index[i].offset,declaration,index[i].easing,index[i].group};
            if(track->count && track->stops[track->count-1].offset==stop.offset && track->stops[track->count-1].group==stop.group){track->stops[track->count-1]=stop;continue;}
            if(track->count==track->capacity){void *p=track->stops;status=grow(effect->owner,&p,&track->capacity,sizeof(*track->stops));if(status!=ASTER_OK)break;track->stops=p;}
            track->stops[track->count++]=stop;
        }
    }
    return status;
}
static const VariableStop *variable_sample(const CssKeyframeEffect *effect,const VariableTrack *track,double progress,bool before)
{
    static const VariableStop first={.offset=0},last={.offset=1};const VariableStop *a=&first,*b=&last;
    size_t low=0,high=track->count;
    while(low<high){size_t middle=low+(high-low)/2;if(track->stops[middle].offset<=progress)low=middle+1;else high=middle;}
    if(low)a=&track->stops[low-1];if(low<track->count)b=&track->stops[low];
    if(a->offset==1){b=a;a=track->count>1?&track->stops[track->count-2]:&first;}
    if(b->offset==0){a=b;b=track->count>1?&track->stops[1]:&last;}
    double span=b->offset-a->offset,local=span>0?(progress-a->offset)/span:1;
    const CssEasing *easing=a->easing?&effect->easings[a->easing-1]:&effect->fallback;
    const VariableStop *selected=css_easing_sample(easing,local,before)<.5?a:b;
    return selected->declaration?selected:NULL;
}
size_t css_keyframes_custom_count(const CssKeyframeEffect *effect)
{return effect && effect->dependencies?effect->dependencies->track_count:0;}
bool css_keyframes_custom_changed(const CssKeyframeEffect *effect,double progress,bool before)
{
    const Dependencies *d=effect?effect->dependencies:NULL;if(!d)return false;
    for(size_t i=0;i<d->track_count;++i)if(d->tracks[i].selected!=variable_sample(effect,&d->tracks[i],progress,before))return true;
    return false;
}
bool css_keyframes_custom_input(const CssKeyframeEffect *effect,size_t index,double progress,bool before,
    const CssComputed *parent,CssVariableInput *out)
{
    const Dependencies *d=effect?effect->dependencies:NULL;if(!d || index>=d->track_count)return false;
    const VariableTrack *track=&d->tracks[index];const VariableStop *stop=variable_sample(effect,track,progress,before);
    if(!stop)return false;const CssSyntax *source=&d->sheet->syntax;
    CssWide wide=css_wide(source,stop->declaration->value);
    if(wide==CSS_REVERT || wide==CSS_REVERT_LAYER)return false;
    *out=(CssVariableInput){.name=track->name,.tainted=true};
    if(wide==CSS_WIDE_NONE){out->syntax=source;out->value=stop->declaration->value;}
    else if(wide==CSS_INHERIT || wide==CSS_UNSET){
        out->syntax=css_variables_get(parent?parent->variables:NULL,track->name);
        if(out->syntax)out->value=(CssRange){0,(uint32_t)out->syntax->count-1};
    }
    return true;
}
static AsterStatus resolve_tracks(CssKeyframeEffect *effect,const CssSheet *sheet,const FrameIndex *index,size_t count,
    CssCascade *cascade,const CssComputed *base,const CssComputed *parent,const CssComputed *initial,
    const CssComputeEnvironment *env,CssVariables *variables)
{
    AsterStatus status=ASTER_OK;
    for(size_t at=0;at<count && status==ASTER_OK;){size_t end=at+1;
        while(end<count && index[end].offset==index[at].offset && index[end].group==index[at].group)++end;
        css_cascade_reset(cascade);
        for(size_t j=at;j<end && status==ASTER_OK;++j){
            if(j>at && index[j].rule==index[j-1].rule)continue;
            status=apply_frame(cascade,sheet,index[j].rule,false);
        }
        CssCascadeResult *result=NULL;if(status==ASTER_OK)status=css_cascade_resolve_in_direction(cascade,variables,css_computed_rtl(base),&result);
        uint32_t id=index[at].easing;
        for(unsigned slot=0;slot<CSS_MOTION_VALUE_COUNT && status==ASTER_OK;++slot){CssComputedValue value={0};
            bool inherited=false;AsterStatus converted=css_computed_keyframe(result,css_motion_property(slot),base,parent,initial,env,&value,&inherited);
            if(converted==ASTER_NOT_FOUND)continue;status=converted;
            if(status==ASTER_OK)status=append(effect,slot,index[at].offset,&value,id,inherited);
            css_transition_value_release(&value);
        }
        css_cascade_result_destroy(result);at=end;
    }
    return status;
}
static void inherit_values(CssKeyframeEffect *effect,const CssComputed *parent,const CssComputed *initial)
{
    for(unsigned slot=0;slot<CSS_MOTION_VALUE_COUNT;++slot)for(size_t i=0;i<effect->tracks[slot].count;++i){Stop *stop=&effect->tracks[slot].stops[i];
        if(!stop->inherited)continue;
        CssComputedValue value=(parent?parent:initial)->values[css_motion_property(slot)];
        css_transition_value_retain(&value);css_transition_value_release(&stop->value);stop->value=value;
    }
}
/* Prepare once before sampling the effect's ordinary properties. Computed
 * custom values are immutable; a discrete selection or base-map change is the
 * only variable invalidation. Source arenas are shared, never copied per stop.
 * Commit the replacement tracks/map together, so OOM leaves the old sample
 * intact and the exact same update can be retried. */
AsterStatus css_keyframes_prepare(CssKeyframeEffect *effect,const CssComputed *base,const CssComputed *parent,
    const CssComputed *initial,const CssComputeEnvironment *env,double progress,bool before)
{
    if(!effect || !base || !initial || !env || !isfinite(progress) || base->owner!=effect->owner ||
        initial->owner!=effect->owner || (parent && parent->owner!=effect->owner))return ASTER_INVALID;
    Dependencies *d=effect->dependencies;if(!d){inherit_values(effect,parent,initial);return ASTER_OK;}
    CssVariables *parent_variables=parent?parent->variables:NULL;
    bool changed=!d->prepared || d->external || d->base!=base->variables || d->parent!=parent_variables;
    for(size_t i=0;i<d->track_count && !changed;++i)changed=d->tracks[i].selected!=variable_sample(effect,&d->tracks[i],progress,before);
    if(!changed){inherit_values(effect,parent,initial);return ASTER_OK;}
    if(d->track_count>SIZE_MAX/sizeof(CssVariableInput))return ASTER_LIMIT;
    CssVariableInput *input=d->track_count?aster_allocate(effect->owner,d->track_count*sizeof(*input)):NULL;
    if(d->track_count && !input)return ASTER_NOMEM;
    const CssSyntax *source=&d->sheet->syntax;
    for(size_t i=0;i<d->track_count;++i){VariableTrack *track=&d->tracks[i];const VariableStop *stop=variable_sample(effect,track,progress,before);
        const CssDeclaration *declaration=stop?stop->declaration:NULL;
        CssWide wide=declaration?css_wide(source,declaration->value):CSS_REVERT;
        const CssSyntax *computed=NULL;
        if(wide==CSS_INHERIT || wide==CSS_UNSET)computed=css_variables_get(parent_variables,track->name);
        else if(wide==CSS_REVERT || wide==CSS_REVERT_LAYER)computed=css_variables_get(base->variables,track->name);
        input[i]=(CssVariableInput){.name=track->name};
        if(declaration && wide==CSS_WIDE_NONE){input[i].syntax=source;input[i].value=declaration->value;}
        else if(computed){input[i].syntax=computed;input[i].value=(CssRange){0,(uint32_t)computed->count-1};}
    }
    CssVariables *variables=NULL;AsterStatus status=css_variables_create(effect->owner,base->variables,input,d->track_count,&variables);
    aster_free(effect->owner,input);CssCascade *cascade=NULL;
    CssKeyframeEffect replacement={.owner=effect->owner,.fallback=effect->fallback};
    if(status==ASTER_OK)status=css_cascade_create(effect->owner,&cascade);
    if(status==ASTER_OK)status=resolve_tracks(&replacement,d->sheet,d->index,d->count,cascade,base,parent,initial,env,variables);
    css_cascade_destroy(cascade);
    if(status==ASTER_OK){
        for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i){Track swap=effect->tracks[i];effect->tracks[i]=replacement.tracks[i];replacement.tracks[i]=swap;}
        effect->properties=replacement.properties;
        css_variables_retain(base->variables);css_variables_retain(parent_variables);
        css_variables_release(d->base);css_variables_release(d->parent);css_variables_release(d->sampled);
        d->base=base->variables;d->parent=parent_variables;d->sampled=variables;variables=NULL;d->prepared=true;d->external=false;
        for(size_t i=0;i<d->track_count;++i)d->tracks[i].selected=variable_sample(effect,&d->tracks[i],progress,before);
    }
    for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i){Track *track=&replacement.tracks[i];
        for(size_t j=0;j<track->count;++j)css_transition_value_release(&track->stops[j].value);
        aster_free(effect->owner,track->stops);}
    css_variables_release(variables);return status;
}
AsterStatus css_keyframes_prepare_computed(CssKeyframeEffect *effect,const CssComputed *base,const CssComputed *parent,
    const CssComputed *initial,const CssComputeEnvironment *env,double progress,bool before)
{
    if(!effect || !base || !initial || !env || !isfinite(progress))return ASTER_INVALID;
    Dependencies *d=effect->dependencies;if(!d){inherit_values(effect,parent,initial);return ASTER_OK;}
    CssVariables *pv=parent?parent->variables:NULL;
    if(d->prepared && d->external && d->base==base->variables && d->parent==pv){inherit_values(effect,parent,initial);return ASTER_OK;}
    CssKeyframeEffect replacement={.owner=effect->owner,.fallback=effect->fallback};CssCascade *cascade=NULL;
    AsterStatus status=css_cascade_create(effect->owner,&cascade);
    if(status==ASTER_OK)status=resolve_tracks(&replacement,d->sheet,d->index,d->count,cascade,base,parent,initial,env,base->variables);
    css_cascade_destroy(cascade);
    if(status==ASTER_OK){
        for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i){Track swap=effect->tracks[i];effect->tracks[i]=replacement.tracks[i];replacement.tracks[i]=swap;}
        effect->properties=replacement.properties;
        css_variables_retain(base->variables);css_variables_retain(base->variables);css_variables_retain(pv);
        css_variables_release(d->base);css_variables_release(d->sampled);css_variables_release(d->parent);
        d->base=d->sampled=base->variables;d->parent=pv;d->prepared=d->external=true;
        for(size_t i=0;i<d->track_count;++i)d->tracks[i].selected=variable_sample(effect,&d->tracks[i],progress,before);
    }
    for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i){Track *track=&replacement.tracks[i];
        for(size_t j=0;j<track->count;++j)css_transition_value_release(&track->stops[j].value);
        aster_free(effect->owner,track->stops);}
    return status;
}
const CssVariables *css_keyframes_variables(const CssKeyframeEffect *effect)
{return effect && effect->dependencies?effect->dependencies->sampled:NULL;}
AsterStatus css_keyframes_resolve(const CssSheet *sheet,uint32_t rule,const CssComputed *base,
    const CssComputed *parent,const CssComputed *initial,const CssComputeEnvironment *env,CssEasing fallback,CssKeyframeEffect **out)
{
    if(out)*out=NULL;
    if(!sheet || !base || !initial || !env || !out || rule>=sheet->rule_count || sheet->rules[rule].kind!=CSS_KEYFRAMES_RULE ||
        base->owner!=sheet->owner || initial->owner!=sheet->owner || (parent && parent->owner!=sheet->owner))return ASTER_INVALID;
    AsterStringView defined_name;if(!name(&sheet->syntax,sheet->rules[rule].prelude,&defined_name))return ASTER_INVALID;
    Aster *a=sheet->owner;size_t count=0;
    for(uint32_t i=rule+1;i<sheet->rule_count;++i)if(sheet->rules[i].kind==CSS_KEYFRAME_RULE && sheet->rules[i].parent==rule){
        size_t n=offsets(&sheet->syntax,sheet->rules[i].prelude,NULL,i);if(n>SIZE_MAX/sizeof(FrameIndex)-count)return ASTER_LIMIT;count+=n;}
    FrameIndex *index=count?aster_allocate(a,count*sizeof(*index)):NULL;if(count && !index)return ASTER_NOMEM;
    size_t used=0;
    for(uint32_t i=rule+1;i<sheet->rule_count;++i)if(sheet->rules[i].kind==CSS_KEYFRAME_RULE && sheet->rules[i].parent==rule){
        size_t n=offsets(&sheet->syntax,sheet->rules[i].prelude,NULL,i);if(n){offsets(&sheet->syntax,sheet->rules[i].prelude,index+used,i);used+=n;}}
    sort(index,count);CssCascade *cascade=NULL;CssKeyframeEffect *effect=aster_allocate(a,sizeof(*effect));
    AsterStatus status=effect?ASTER_OK:ASTER_NOMEM;if(effect)*effect=(CssKeyframeEffect){.owner=a,.fallback=fallback};
    if(status==ASTER_OK && count)status=css_cascade_create(a,&cascade);
    /* CSS Animations 2 groups equal offsets only when their easing matches.
     * Keep each group's earliest source position, then cascade inside it. */
    for(size_t i=0;i<count && status==ASTER_OK;++i){
        css_cascade_reset(cascade);status=apply_frame(cascade,sheet,index[i].rule,true);CssCascadeResult *result=NULL;
        if(status==ASTER_OK)status=css_cascade_resolve_in_direction(cascade,base->variables,css_computed_rtl(base),&result);
        CssEasing easing;if(status==ASTER_OK)status=css_computed_keyframe_easing(result,base,parent,env,fallback,&easing);
        if(status==ASTER_OK)status=easing_id(effect,easing,&index[i].easing);
        css_cascade_result_destroy(result);
    }
    for(size_t at=0;at<count;){size_t end=at+1;while(end<count && index[end].offset==index[at].offset)++end;
        for(size_t j=at;j<end;++j){index[j].group=index[j].rule;
            for(size_t k=at;k<j;++k)if(index[k].easing==index[j].easing){index[j].group=index[k].group;break;}}
        at=end;
    }
    if(status==ASTER_OK)sort(index,count);
    if(status==ASTER_OK)status=dependencies_build(effect,(CssSheet *)sheet,index,count);
    if(status==ASTER_OK){
        if(effect->dependencies){effect->dependencies->index=index;effect->dependencies->count=count;index=NULL;
            status=css_keyframes_prepare(effect,base,parent,initial,env,0,false);}
        else status=resolve_tracks(effect,sheet,index,count,cascade,base,parent,initial,env,base->variables);
    }
    if(status==ASTER_OK && (effect->properties&2))status=css_transform_live_create(a,NULL,NULL,&effect->live[0]);
    if(status==ASTER_OK && (effect->properties&(1u<<CSS_MOTION_TRANSLATE_SLOT)))status=css_transform_live_create(a,NULL,NULL,&effect->live[1]);
    css_cascade_destroy(cascade);aster_free(a,index);
    if(status!=ASTER_OK){css_keyframes_destroy(effect);return status;}*out=effect;return ASTER_OK;
}
static CssTransformList *transform(const CssComputedValue *v)
{return v->kind==CSS_COMPUTED_TRANSFORM?v->data.transform:NULL;}
AsterStatus css_keyframes_sample_at(CssKeyframeEffect *effect,unsigned slot,double progress,bool before,
    const CssComputedValue *underlying,const CssComputedValue *current_color,double width,double height,CssComputedValue *out)
{
    if(!effect || slot>=CSS_MOTION_VALUE_COUNT || !isfinite(progress) || !underlying || !current_color || !out)return ASTER_INVALID;
    *out=(CssComputedValue){0};Track *track=&effect->tracks[slot];if(!track->count)return ASTER_NOT_FOUND;
    /* The synthetic endpoint is a reference to today's underlying value, not
     * yesterday's style captured when the animation was first created. */
    Stop first={.offset=0,.value=*underlying},last={.offset=1,.value=*underlying};const Stop *a=&first,*b=&last;
    size_t low=0,high=track->count;
    while(low<high){size_t middle=low+(high-low)/2;if(track->stops[middle].offset<=progress)low=middle+1;else high=middle;}
    if(low)a=&track->stops[low-1];if(low<track->count)b=&track->stops[low];
    if(a->offset==1){b=a;a=track->count>1?&track->stops[track->count-2]:&first;}
    if(b->offset==0){a=b;b=track->count>1?&track->stops[1]:&last;}
    double span=b->offset-a->offset,local=span>0?(progress-a->offset)/span:1;
    const CssEasing *easing=a->easing?&effect->easings[a->easing-1]:&effect->fallback;
    double p=css_easing_sample(easing,local,before);
    CssComputedValue from=a->value.kind==CSS_COMPUTED_CURRENT_COLOR?*current_color:a->value;
    CssComputedValue to=b->value.kind==CSS_COMPUTED_CURRENT_COLOR?*current_color:b->value;
    if(slot==1 || slot==CSS_MOTION_TRANSLATE_SLOT){CssTransformList *live=effect->live[slot!=1];CssTransformList *a=transform(&from),*b=transform(&to),*saved_a=NULL,*saved_b=NULL;AsterStatus status=ASTER_OK;
        if(css_transform_is_live(a)){status=css_transform_snapshot(effect->owner,a,width,height,&saved_a);a=saved_a;}
        if(status==ASTER_OK && css_transform_is_live(b)){status=css_transform_snapshot(effect->owner,b,width,height,&saved_b);b=saved_b;}
        if(status==ASTER_OK)status=css_transform_live_segment(live,a,b,p);
        css_transform_release(saved_a);css_transform_release(saved_b);
        if(status!=ASTER_OK)return status;*out=(CssComputedValue){.kind=CSS_COMPUTED_TRANSFORM,.data.transform=live};css_transform_retain(live);return ASTER_OK;}
    if(slot==CSS_MOTION_FILTER_SLOT)return css_filter_interpolate(effect->owner,&from,&to,p,out);
    if(slot>=CSS_MOTION_WIDTH_SLOT)return css_size_interpolate(effect->owner,&from,&to,p,out);
    return css_motion_interpolate(&from,&to,p,out)?ASTER_OK:ASTER_INVALID;
}

AsterStatus css_keyframes_sample(CssKeyframeEffect *effect,unsigned slot,double progress,bool before,
    const CssComputedValue *underlying,const CssComputedValue *current_color,CssComputedValue *out)
{return css_keyframes_sample_at(effect,slot,progress,before,underlying,current_color,0,0,out);}
