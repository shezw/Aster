/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "coverage.h"
#include <agg_math.h>
#include <agg_trans_affine.h>
#include <agg_math_stroke.h>
#include <agg_vpgen_clip_polygon.h>
#include <algorithm>
#include <cmath>
#include <cstring>

struct Polygon {
    using value_type=AsterCoveragePoint;
    const value_type *points;
    unsigned count;
    const value_type &operator[](unsigned i) const {return points[i];}
    unsigned size() const {return count;}
};

extern "C" double aster_polygon_area(const AsterCoveragePoint *points,unsigned n)
{
    return n<3?0:agg::calc_polygon_area(Polygon{points,n});
}

extern "C" unsigned aster_clip_plane(const AsterCoveragePoint *points,unsigned n,
                                     AsterCoveragePoint *out,double a,double b,double cut)
{
    if(!n)return 0;
    unsigned inside=0;
    for(unsigned i=0;i<n;++i)inside+=(a*points[i].x+b*points[i].y>=cut);
    if(!inside)return 0;
    if(inside==n){std::memmove(out,points,n*sizeof(*out));return n;}

    // Rotate the one finite plane onto AGG's left clipping edge. The other
    // three edges enclose the polygon. Anchor locally to preserve precision.
    double length=std::hypot(a,b),nx=a/length,ny=b/length;
    const auto base=points[0];
    double left=(cut-(a*base.x+b*base.y))/length;
    auto project=[&](AsterCoveragePoint p){
        double x=p.x-base.x,y=p.y-base.y;
        return AsterCoveragePoint{nx*x+ny*y,-ny*x+nx*y};
    };
    double right=0,bottom=0,top=0;
    for(unsigned i=1;i<n;++i){
        auto q=project(points[i]);
        right=std::max(right,q.x);bottom=std::min(bottom,q.y);top=std::max(top,q.y);
    }
    agg::vpgen_clip_polygon clip;
    clip.clip_box(left,bottom,right,top);
    clip.move_to(0,0);
    unsigned count=0;
    for(unsigned i=0;i<=n;++i){
        if(i){auto q=project(points[i%n]);clip.line_to(q.x,q.y);}
        double x,y;
        while(clip.vertex(&x,&y)!=agg::path_cmd_stop){
            AsterCoveragePoint q={base.x+nx*x-ny*y,base.y+ny*x+nx*y};
            if(count && q.x==out[count-1].x && q.y==out[count-1].y)continue;
            if(i==n && count && q.x==out[0].x && q.y==out[0].y)continue;
            if(count<n+1)out[count++]=q;
        }
    }
    return count;
}

extern "C" int aster_stroke_segment_contains(AsterCoveragePoint a,AsterCoveragePoint b,
                                             AsterCoveragePoint q,double r)
{
    const double u=agg::calc_segment_point_u(a.x,a.y,b.x,b.y,q.x,q.y);
    return u>=0 && u<=1 && agg::calc_segment_point_sq_distance(a.x,a.y,b.x,b.y,q.x,q.y,u)<=r*r;
}

extern "C" int aster_stroke_disc_contains(AsterCoveragePoint p,AsterCoveragePoint q,double r)
{
    return agg::calc_sq_distance(p.x,p.y,q.x,q.y)<=r*r;
}

namespace {
struct JoinVertices {
    using value_type=agg::point_d;
    value_type point[2];
    unsigned count=0;
    void remove_all(){count=0;}
    // Both SVG miter-revert and bevel emit at most the two endpoints.
    void add(value_type v){point[count++]=v;}
};
bool triangle(agg::point_d a,agg::point_d b,agg::point_d c,AsterCoveragePoint q)
{
    // AGG uses a directed edge convention. Test the reverse winding too
    // because Canvas/SVG stroke hit testing includes its boundary.
    return agg::point_in_triangle(a.x,a.y,b.x,b.y,c.x,c.y,q.x,q.y) ||
           agg::point_in_triangle(c.x,c.y,b.x,b.y,a.x,a.y,q.x,q.y);
}
}
extern "C" int aster_stroke_join_contains(AsterCoveragePoint incoming,AsterCoveragePoint outgoing,
                                          AsterCoveragePoint query,double r,double limit,int miter)
{
    const agg::vertex_dist a(-incoming.x,-incoming.y),p(0,0),b(outgoing.x,outgoing.y);
    const double turn=agg::cross_product(a.x,a.y,0,0,b.x,b.y);
    if(std::abs(turn)<1e-14)return false;
    const double side=turn<0?r:-r;
    const agg::point_d left(side*incoming.y,-side*incoming.x);
    const agg::point_d right(side*outgoing.y,-side*outgoing.x);
    if(triangle({0,0},left,right,query))return true;
    if(!miter)return false;
    agg::math_stroke<JoinVertices> stroke;
    stroke.width(2*side);
    stroke.miter_limit(limit);
    stroke.line_join(agg::miter_join_revert);
    JoinVertices vertices;
    stroke.calc_join(vertices,a,p,b,1,1);
    return vertices.count==1 && triangle(left,vertices.point[0],right,query);
}

extern "C" void aster_sample_grid_row(AsterCoveragePoint *row,unsigned columns,unsigned rows,unsigned j,
                                      double x,double y,double dx,double dy,double ex,double ey)
{
    const agg::trans_affine map(dx,dy,ex,ey,x,y);
    for(unsigned i=0;i<columns;++i){
        row[i]={(i+.5)/columns-.5,(j+.5)/rows-.5};
        map.transform(&row[i].x,&row[i].y);
    }
}
