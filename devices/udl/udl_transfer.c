#include "udl_transfer.h"
#include <string.h>

bool udl_bulk_transport_init(struct udl_bulk_transport *t,size_t max_transfer,
                             size_t max_packet,udl_bulk_submit submit,void *context) {
    if(!t || !max_transfer || !max_packet || max_packet>max_transfer || !submit)return false;
    *t=(struct udl_bulk_transport){max_transfer,max_packet,submit,context};
    return true;
}
bool udl_bulk_transport_submit(struct udl_bulk_transport *t,const uint8_t *data,size_t size) {
    if(!t || !t->submit || !data || !size || size>t->max_transfer)return false;
    size_t offset=0;
    while(offset<size) {
        size_t n=t->max_packet<size-offset?t->max_packet:size-offset;
        if(!t->submit(t->context,data+offset,n))return false;
        offset+=n;
    }
    return true;
}

#define UDL_MAX_CMD_PIXELS 255u
#define UDL_RLX_HEADER 7u
#define UDL_RLX_MIN_PIXELS 2u

static const uint8_t udl_standard_channel_payload[16]={
    0x57,0xcd,0xdc,0xa7,0x1c,0x88,0x5e,0x15,
    0x60,0xfe,0xc6,0x97,0x16,0x3d,0x47,0xf2
};

bool udl_encode_register_write(uint8_t reg, uint8_t value,
                               uint8_t *out, size_t out_capacity,
                               size_t *out_size) {
    if (!out || !out_size || out_capacity < 4) return false;
    out[0]=0xaf; out[1]=0x20; out[2]=reg; out[3]=value;
    *out_size=4;
    return true;
}

bool udl_encode_blank_mode(enum udl_blank_mode mode,
                           uint8_t *out, size_t out_capacity,
                           size_t *out_size) {
    switch (mode) {
    case UDL_BLANK_MODE_ON:
    case UDL_BLANK_MODE_BLANKED:
    case UDL_BLANK_MODE_VSYNC_OFF:
    case UDL_BLANK_MODE_HSYNC_OFF:
    case UDL_BLANK_MODE_POWERDOWN:
        return udl_encode_register_write(0x1f,(uint8_t)mode,
                                         out,out_capacity,out_size);
    default:
        return false;
    }
}

static uint16_t udl_lfsr16(uint16_t actual) {
    uint32_t lv=0xffffu;
    while (actual--) lv=((lv<<1)|(((lv>>15)^(lv>>4)^(lv>>2)^(lv>>1))&1u))&0xffffu;
    return (uint16_t)lv;
}
static bool append_reg(uint8_t *out,size_t cap,size_t *pos,uint8_t reg,uint8_t value) {
    if (*pos>cap || cap-*pos<4) return false;
    out[(*pos)++]=0xaf; out[(*pos)++]=0x20; out[(*pos)++]=reg; out[(*pos)++]=value;
    return true;
}
static bool append_reg16(uint8_t *out,size_t cap,size_t *pos,uint8_t reg,uint16_t value,bool be) {
    uint8_t hi=(uint8_t)(value>>8),lo=(uint8_t)value;
    if (be) return append_reg(out,cap,pos,reg,hi)&&append_reg(out,cap,pos,(uint8_t)(reg+1),lo);
    return append_reg(out,cap,pos,reg,lo)&&append_reg(out,cap,pos,(uint8_t)(reg+1),hi);
}
static bool append_lfsr16(uint8_t *out,size_t cap,size_t *pos,uint8_t reg,uint16_t value) {
    return append_reg16(out,cap,pos,reg,udl_lfsr16(value),false);
}
bool udl_encode_mode_setup(const struct udl_mode_timing *mode,
                           uint8_t *out,size_t out_capacity,size_t *out_size) {
    if(!mode||!out||!out_size||!mode->hdisplay||!mode->vdisplay||
       mode->hdisplay>mode->htotal||mode->hsync_start>=mode->hsync_end||
       mode->hsync_end>mode->htotal||mode->vdisplay>mode->vtotal||
       mode->vsync_start>=mode->vsync_end||mode->vsync_end>mode->vtotal||
       mode->clock_khz<5||mode->clock_khz/5>UINT16_MAX) return false;
    uint32_t base8=(uint32_t)mode->hdisplay*mode->vdisplay;
    if(base8>UINT32_MAX/2u) return false; base8*=2u;
    uint32_t xds=(uint32_t)mode->htotal-mode->hsync_start, xde=xds+mode->hdisplay;
    uint32_t yds=(uint32_t)mode->vtotal-mode->vsync_start, yde=yds+mode->vdisplay;
    uint32_t hs=(uint32_t)mode->hsync_end-mode->hsync_start+1u;
    uint32_t vs=(uint32_t)mode->vsync_end-mode->vsync_start;
    if(xde>UINT16_MAX||yde>UINT16_MAX||hs>UINT16_MAX||vs>UINT16_MAX) return false;
    uint8_t tmp[160]; size_t p=0;
    if(!append_reg(tmp,sizeof tmp,&p,0xff,0x00)||!append_reg(tmp,sizeof tmp,&p,0x00,0x00)||
       !append_reg(tmp,sizeof tmp,&p,0x20,0x00)||!append_reg(tmp,sizeof tmp,&p,0x21,0x00)||
       !append_reg(tmp,sizeof tmp,&p,0x22,0x00)||!append_reg(tmp,sizeof tmp,&p,0x26,(uint8_t)(base8>>16))||
       !append_reg(tmp,sizeof tmp,&p,0x27,(uint8_t)(base8>>8))||!append_reg(tmp,sizeof tmp,&p,0x28,(uint8_t)base8)||
       !append_lfsr16(tmp,sizeof tmp,&p,0x01,(uint16_t)xds)||!append_lfsr16(tmp,sizeof tmp,&p,0x03,(uint16_t)xde)||
       !append_lfsr16(tmp,sizeof tmp,&p,0x05,(uint16_t)yds)||!append_lfsr16(tmp,sizeof tmp,&p,0x07,(uint16_t)yde)||
       !append_lfsr16(tmp,sizeof tmp,&p,0x09,(uint16_t)(mode->htotal-1u))||!append_lfsr16(tmp,sizeof tmp,&p,0x0b,1)||
       !append_lfsr16(tmp,sizeof tmp,&p,0x0d,(uint16_t)hs)||!append_reg16(tmp,sizeof tmp,&p,0x0f,mode->hdisplay,true)||
       !append_lfsr16(tmp,sizeof tmp,&p,0x11,mode->vtotal)||!append_lfsr16(tmp,sizeof tmp,&p,0x13,0)||
       !append_lfsr16(tmp,sizeof tmp,&p,0x15,(uint16_t)vs)||!append_reg16(tmp,sizeof tmp,&p,0x17,mode->vdisplay,true)||
       !append_reg16(tmp,sizeof tmp,&p,0x1b,(uint16_t)(mode->clock_khz/5u),false)||
       !append_reg(tmp,sizeof tmp,&p,0x1f,UDL_BLANK_MODE_ON)||!append_reg(tmp,sizeof tmp,&p,0xff,0xff)) return false;
    if(sizeof tmp-p<9 || out_capacity<p) return false;
    tmp[p++]=0xaf;tmp[p++]=0x6a;tmp[p++]=0;tmp[p++]=0;tmp[p++]=0;tmp[p++]=1;tmp[p++]=0;tmp[p++]=0;tmp[p++]=0;
    if(out_capacity<p) return false;
    memcpy(out,tmp,p); *out_size=p; return true;
}

bool udl_build_standard_channel_request(struct udl_control_request *out) {
    if (!out) return false;
    struct udl_control_request next={
        .request_type=0x40, .request=0x12, .value=0, .index=0
    };
    memcpy(next.payload,udl_standard_channel_payload,sizeof next.payload);
    *out=next;
    return true;
}

static uint16_t pixel32_to_565(uint32_t p) {
    return (uint16_t)(((p >> 3) & 0x001fu) |
                      ((p >> 5) & 0x07e0u) |
                      ((p >> 8) & 0xf800u));
}

static uint16_t pixel_value(const uint8_t *p, unsigned log_bpp) {
    if (log_bpp == 1) return (uint16_t)p[0] | (uint16_t)p[1] << 8;
    uint32_t v=(uint32_t)p[0] | (uint32_t)p[1] << 8 |
               (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
    return pixel32_to_565(v);
}

static void put_be16(uint8_t *p, uint16_t v) {
    p[0]=(uint8_t)(v >> 8); p[1]=(uint8_t)v;
}

bool udl_encode_hline16(const uint8_t *pixels, size_t pixel_count,
                        unsigned log_bpp, uint32_t device_byte_offset,
                        uint8_t *out, size_t cap, size_t *out_size,
                        uint32_t *next_device_byte_offset) {
    if (!pixels || !pixel_count || pixel_count > UDL_MAX_CMD_PIXELS ||
        (log_bpp != 1 && log_bpp != 2) || !out || !out_size ||
        !next_device_byte_offset || cap < UDL_RLX_HEADER + UDL_RLX_MIN_PIXELS)
        return false;
    size_t bytes=(size_t)1u << log_bpp;
    if (pixel_count > SIZE_MAX / bytes) return false;
    if (device_byte_offset > UINT32_MAX - (uint32_t)(pixel_count*bytes))return false;
    uint64_t device_address=((uint64_t)(device_byte_offset >> log_bpp))*2u;
    if (device_address>UINT32_MAX)return false;

    /* Header and the two count bytes. The command count describes all pixels;
     * raw count is patched as each raw span is closed, matching udl_transfer.c. */
    size_t pos=0;
    out[pos++]=0xaf; out[pos++]=0x6b;
    out[pos++]=(uint8_t)(device_address >> 16);
    out[pos++]=(uint8_t)(device_address >> 8);
    out[pos++]=(uint8_t)device_address;
    size_t command_count=pos++; size_t raw_count=pos++;
    size_t raw_start=0, i=0;
    while (i<pixel_count) {
        uint16_t value=pixel_value(pixels+i*bytes,log_bpp);
        size_t run=1;
        while (i+run<pixel_count && run<256 &&
               pixel_value(pixels+(i+run)*bytes,log_bpp)==value)run++;
        if (pos + 2 + (run>1 ? 1 : 0) > cap) return false;
        put_be16(out+pos,value); pos+=2;
        if (run>1) {
            size_t raw_span=i+1-raw_start;
            if (!raw_span || raw_span>256)return false;
            out[raw_count]=(uint8_t)(raw_span & 0xffu);
            out[pos++]=(uint8_t)((run-1)&0xffu);
            i+=run; raw_start=i;
            if (i<pixel_count) {
                if (pos>=cap)return false;
                raw_count=pos++;
            }
        } else {
            i++;
        }
    }
    size_t raw_span=pixel_count-raw_start;
    if (raw_span) {
        if (raw_span>256)return false;
        out[raw_count]=(uint8_t)(raw_span&0xffu);
    } else if (raw_count==pos) {
        /* A trailing repeat has no unused raw-count byte. */
    }
    out[command_count]=(uint8_t)(pixel_count&0xffu);
    *out_size=pos;
    *next_device_byte_offset=device_byte_offset+(uint32_t)(pixel_count*bytes);
    return true;
}

bool udl_parse_vendor_descriptor(const uint8_t *data, size_t size,
                                 struct udl_vendor_descriptor *out) {
    if (!data || !out || size < 5) return false;
    struct udl_vendor_descriptor next={0};
    size_t length=data[0];
    if (length < 5 || length > size) return false;
    if (data[1]!=0x5f || data[2]!=1 || data[3]!=0 || data[4]!=length-2) {
        *out=next;
        return true; /* The kernel permits an unrecognized descriptor. */
    }
    next.recognized=true;
    size_t pos=5;
    while (pos<length) {
        if (length-pos<3) return false;
        uint16_t key=(uint16_t)data[pos]|(uint16_t)data[pos+1]<<8;
        size_t value_length=data[pos+2]; pos+=3;
        if (value_length>length-pos) return false;
        if (key==0x0200 && value_length==4) {
            next.max_area=(uint32_t)data[pos]|(uint32_t)data[pos+1]<<8|
                          (uint32_t)data[pos+2]<<16|(uint32_t)data[pos+3]<<24;
            next.max_area_present=true;
        }
        pos+=value_length;
    }
    *out=next;
    return true;
}
