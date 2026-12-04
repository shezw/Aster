/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_ELEMENT_H
#define ASTER_SVG_ELEMENT_H
#include "../dom/dom_internal.h"
static inline bool svg_element(const AsterNode *n,const char *name)
{return n && n->type==ASTER_NODE_ELEMENT && n->ns==ASTER_NS_SVG && !strcmp(html_string(&n->name),name);}
static inline bool svg_outer(const AsterNode *n)
{return svg_element(n,"svg") && (!n->parent || n->parent->ns!=ASTER_NS_SVG);}
static inline bool svg_definition(const AsterNode *n)
{
    static const char *const names[]={"style","title","desc","metadata","script","defs","symbol","linearGradient","radialGradient","clipPath","mask","pattern","marker"};
    for(size_t i=0;i<sizeof(names)/sizeof(*names);++i)if(svg_element(n,names[i]))return true;
    return false;
}
#endif
