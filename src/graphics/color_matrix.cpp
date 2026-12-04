/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define EIGEN_NO_MALLOC
#define EIGEN_DONT_PARALLELIZE
#include <Eigen/Core>
#include <cstdint>
#include <cstddef>
#include <algorithm>

/* Rows/columns of the supplied matrix are in decreasing ARGB significance.
 * All temporary matrices have fixed maximum dimensions and live on the stack. */
extern "C" void aster_eigen_transfer(uint32_t *pixels,size_t count,const double coefficients[4][4])
{
    using Bytes=Eigen::Matrix<uint8_t,4,Eigen::Dynamic,Eigen::ColMajor,4,8>;
    using Values=Eigen::Matrix<double,4,Eigen::Dynamic,Eigen::ColMajor,4,8>;
    uint32_t first=1;
    bool little=*reinterpret_cast<uint8_t *>(&first)==1;
    Eigen::Matrix4d transform;
    for(int i=0;i<4;++i)for(int j=0;j<4;++j)
        transform(i,j)=coefficients[little?3-i:i][little?3-j:j];
    int alpha=little?3:0;
    while(count){
        int n=static_cast<int>(std::min<size_t>(8,count));
        Eigen::Map<Bytes> data(reinterpret_cast<uint8_t *>(pixels),4,n);
        Values result(4,n);
        result.noalias()=transform*data.cast<double>();
        const auto limit=result.row(alpha).cwiseMax(0.).cwiseMin(255.).eval();
        for(int row=0;row<4;++row)
            data.row(row)=(result.row(row).cwiseMax(0.).cwiseMin(limit).array()+.5).cast<uint8_t>();
        pixels+=n;
        count-=n;
    }
}

extern "C" void aster_flip_coverage(uint8_t *dst,const uint8_t *src,size_t length)
{
    std::reverse_copy(src,src+length,dst);
}

/* A fully covered source interval has one CSS weight. Reduce contiguous
 * channels directly; a virtual SVG supplies one cached tile row at a time. */
extern "C" void aster_pixel_accumulate(const uint32_t *pixels,unsigned count,double weight,double total[4])
{
    using Row = Eigen::Matrix<uint8_t,4,Eigen::Dynamic>;
    while(count){
        const unsigned n=std::min(count,65536u);
        Eigen::Map<const Row> bytes(reinterpret_cast<const uint8_t *>(pixels),4,n);
        const Eigen::Vector4d channels=bytes.cast<uint32_t>().rowwise().sum().cast<double>()*weight;
        Eigen::Map<Eigen::Vector4d> dest(total);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
        dest+=channels.reverse();
#else
        dest+=channels;
#endif
        pixels+=n;count-=n;
    }
}
