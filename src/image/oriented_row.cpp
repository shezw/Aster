/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define EIGEN_NO_MALLOC
#define EIGEN_DONT_PARALLELIZE
#include <Eigen/Core>
#include <algorithm>
#include <cstdint>

/* JPEG delivers one horizontal scanline. Let Eigen scatter it into a
 * column for transposed EXIF orientations; no second decoded surface. */
extern "C" void aster_store_oriented_row(uint32_t *dest,const uint32_t *source,
    unsigned w,unsigned h,unsigned y,unsigned orientation)
{
    using Row=Eigen::Matrix<uint32_t,Eigen::Dynamic,1>;
    if(orientation<5){
        std::reverse(dest,dest+w);
        return;
    }
    unsigned column=orientation==6 || orientation==7?h-1-y:y;
    Eigen::Map<Row,0,Eigen::InnerStride<Eigen::Dynamic>> out(dest+column,w,Eigen::InnerStride<Eigen::Dynamic>(h));
    Eigen::Map<const Row> in(source,w);
    if(orientation>=7)out=in.reverse();
    else out=in;
}
