/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "jpeg_metadata.h"
#include <string.h>
#include <limits.h>
enum { SOI_FF, SOI_D8, MARK_FF, MARK_CODE, LENGTH_HI, LENGTH_LO, SEGMENT, ENTROPY, ENTROPY_FF };
static uint32_t word(const unsigned char *p,unsigned n,bool little)
{
    uint32_t value=0;
    for(unsigned i=0;i<n;++i)value=(value<<8)|p[little?n-1-i:i];
    return value;
}
static void exif_byte(AsterJpegMetadata *m,unsigned char byte)
{
    uint32_t i=m->offset;
    if(i<sizeof(m->header))m->header[i]=byte;
    if(i==13){
        m->little=m->header[6]=='I' && m->header[7]=='I';
        m->exif=!memcmp(m->header,"Exif\0\0",6) &&
            (m->little || (m->header[6]=='M' && m->header[7]=='M')) &&
            word(m->header+8,2,m->little)==42;
        if(!m->exif)return;
        uint32_t offset=word(m->header+10,4,m->little);
        if(offset<8 || offset>m->segment_size-8){m->exif=false;return;}
        m->ifd_offset=offset+6;
    }
    if(!m->exif || i<m->ifd_offset)return;
    uint32_t j=i-m->ifd_offset;
    if(j<2){
        m->count[j]=byte;
        if(j==1){
            m->entries=word(m->count,2,m->little);
            m->have_ifd=m->entries<=(m->segment_size-m->ifd_offset-2)/12;
        }
        return;
    }
    if(!m->have_ifd || (j-2)/12>=m->entries)return;
    unsigned position=(j-2)%12;m->entry[position]=byte;
    if(position==11 && !m->orientation && word(m->entry,2,m->little)==0x112 &&
       word(m->entry+2,2,m->little)==3 && word(m->entry+4,4,m->little)==1){
        uint32_t orientation=word(m->entry+8,2,m->little);
        if(orientation>=1 && orientation<=8)m->orientation=(unsigned char)orientation;
    }
}
static void segment_end(AsterJpegMetadata *m)
{
    if(m->marker==0xda){m->scan=true;m->state=ENTROPY;}
    else m->state=MARK_FF;
}
static void marker(AsterJpegMetadata *m,unsigned char byte,bool entropy)
{
    if(byte==0xff)return;
    if(entropy && (byte==0 || (byte>=0xd0 && byte<=0xd7))){m->state=ENTROPY;return;}
    if(byte==0xd9){m->done=m->scan;m->error=!m->scan;return;}
    if(byte==0 || byte==0xd8 || (byte>=0xd0 && byte<=0xd7)){m->error=true;return;}
    if(byte==1){m->state=entropy?ENTROPY:MARK_FF;return;}
    m->marker=byte;m->state=LENGTH_HI;
}
void aster_jpeg_metadata_feed(AsterJpegMetadata *m,const unsigned char *data,size_t length)
{
    for(size_t i=0;i<length && !m->error && !m->done;++i){
        /* Entropy bytes and unrelated APP payloads need no per-byte parsing. */
        if(m->state==ENTROPY){
            const unsigned char *next=memchr(data+i,0xff,length-i);
            if(!next)return;
            i=(size_t)(next-data);m->state=ENTROPY_FF;continue;
        }
        bool frame=(m->marker==0xc0 || m->marker==0xc1 || m->marker==0xc2) && m->offset<5;
        bool exif=m->marker==0xe1 && !m->orientation && (m->offset<14 || m->exif);
        if(m->state==SEGMENT && !frame && !exif){
            size_t skip=length-i;if(skip>m->remaining)skip=m->remaining;
            m->remaining-=(uint32_t)skip;m->offset+=(uint32_t)skip;i+=skip-1;
            if(!m->remaining)segment_end(m);
            continue;
        }
        unsigned char byte=data[i];
        switch(m->state){
        case SOI_FF: if(byte!=0xff)m->error=true;else m->state=SOI_D8;break;
        case SOI_D8: if(byte!=0xd8)m->error=true;else m->state=MARK_FF;break;
        case MARK_FF: if(byte!=0xff)m->error=true;else m->state=MARK_CODE;break;
        case MARK_CODE: marker(m,byte,false);break;
        case LENGTH_HI: m->length=(uint16_t)byte<<8;m->state=LENGTH_LO;break;
        case LENGTH_LO:
            m->length|=byte;
            if(m->length<2){m->error=true;break;}
            m->remaining=m->segment_size=m->length-2;m->offset=0;
            m->exif=m->have_ifd=false;m->state=SEGMENT;
            if(!m->remaining)segment_end(m);
            break;
        case SEGMENT:
            if((m->marker==0xc0 || m->marker==0xc1 || m->marker==0xc2) && m->offset<5){
                m->frame[m->offset]=byte;
                if(m->offset==4){
                    uint32_t height=word(m->frame+1,2,false),width=word(m->frame+3,2,false);
                    if((uint64_t)width*height>INT_MAX/4)m->size_limit=true;
                }
            }
            if(m->marker==0xe1)exif_byte(m,byte);
            ++m->offset;if(!--m->remaining)segment_end(m);break;
        case ENTROPY: if(byte==0xff)m->state=ENTROPY_FF;break;
        case ENTROPY_FF: marker(m,byte,true);break;
        }
    }
}
