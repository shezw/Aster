/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_JPEG_METADATA_H
#define ASTER_JPEG_METADATA_H
#include "bitmap_internal.h"
/* Streaming marker/EXIF observer; constant space even for large APP segments.
 * TIFF offsets are relative to the current APP1, never pointers into a file. */
typedef struct {
    uint32_t remaining, offset, segment_size, ifd_offset, entries;
    uint16_t length;
    unsigned char state, marker, orientation, header[14], entry[12], count[2], frame[5];
    bool scan, done, error, exif, little, have_ifd, size_limit;
} AsterJpegMetadata;
void aster_jpeg_metadata_feed(AsterJpegMetadata *,const unsigned char *,size_t);
#endif
