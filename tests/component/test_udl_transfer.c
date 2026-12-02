#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "udl_transfer.h"

static uint8_t submitted[128];
static size_t submitted_size,submit_calls,fail_call;
static bool submit_bulk(void *ctx,const uint8_t *p,size_t n) {
    assert(ctx==&submitted_size && p && n<=sizeof submitted-submitted_size);
    if(fail_call && submit_calls+1==fail_call){submit_calls++;return false;}
    memcpy(submitted+submitted_size,p,n);submitted_size+=n;submit_calls++;return true;
}

int main(void) {
    struct udl_bulk_transport transport;
    assert(!udl_bulk_transport_init(NULL,64,16,submit_bulk,&submitted_size));
    assert(!udl_bulk_transport_init(&transport,0,16,submit_bulk,&submitted_size));
    assert(!udl_bulk_transport_init(&transport,64,0,submit_bulk,&submitted_size));
    assert(!udl_bulk_transport_init(&transport,64,16,NULL,&submitted_size));
    assert(udl_bulk_transport_init(&transport,64,16,submit_bulk,&submitted_size));
    uint8_t bulk[37];for(size_t i=0;i<sizeof bulk;i++)bulk[i]=(uint8_t)i;
    submitted_size=submit_calls=fail_call=0;
    assert(udl_bulk_transport_submit(&transport,bulk,sizeof bulk));
    assert(submitted_size==sizeof bulk&&submit_calls==3&&!memcmp(submitted,bulk,sizeof bulk));
    assert(!udl_bulk_transport_submit(&transport,bulk,65)&&submit_calls==3);
    fail_call=2;submitted_size=submit_calls=0;
    assert(!udl_bulk_transport_submit(&transport,bulk,sizeof bulk));
    assert(submit_calls==2&&submitted_size==16&&!memcmp(submitted,bulk,16));
    assert(!udl_bulk_transport_submit(&transport,NULL,1));
    uint8_t reg_cmd[4]={0}; size_t reg_size=0;
    assert(udl_encode_register_write(0xff,0x00,reg_cmd,sizeof reg_cmd,&reg_size));
    assert(reg_size==4 && reg_cmd[0]==0xaf && reg_cmd[1]==0x20 &&
           reg_cmd[2]==0xff && reg_cmd[3]==0x00);
    assert(!udl_encode_register_write(0,0,reg_cmd,3,&reg_size));
    assert(!udl_encode_register_write(0,0,NULL,4,&reg_size));
    assert(udl_encode_blank_mode(UDL_BLANK_MODE_POWERDOWN,reg_cmd,sizeof reg_cmd,&reg_size));
    assert(reg_size==4 && reg_cmd[2]==0x1f && reg_cmd[3]==0x07);
    assert(udl_encode_blank_mode(UDL_BLANK_MODE_ON,reg_cmd,sizeof reg_cmd,&reg_size));
    assert(reg_cmd[3]==0x00);
    struct udl_mode_timing mode={640,800,656,752,480,525,490,492,25175};
    uint8_t mode_cmd[256]={0}; size_t mode_size=0;
    assert(udl_encode_mode_setup(&mode,mode_cmd,sizeof mode_cmd,&mode_size));
    assert(mode_cmd[0]==0xaf&&mode_cmd[1]==0x20&&mode_cmd[2]==0xff&&mode_cmd[3]==0x00);
    assert(mode_cmd[4]==0xaf&&mode_cmd[5]==0x20&&mode_cmd[6]==0x00&&mode_cmd[7]==0x00);
    assert(mode_cmd[mode_size-9]==0xaf&&mode_cmd[mode_size-8]==0x6a&&
           mode_cmd[mode_size-4]==0x01&&mode_cmd[mode_size-1]==0x00);
    assert(!udl_encode_mode_setup(&(struct udl_mode_timing){640,800,752,656,480,525,490,492,25175},mode_cmd,sizeof mode_cmd,&mode_size));
    memset(mode_cmd,0xa5,sizeof mode_cmd);
    assert(!udl_encode_mode_setup(&mode,mode_cmd,8,&mode_size));
    for(size_t i=0;i<sizeof mode_cmd;i++) assert(mode_cmd[i]==0xa5);

    struct udl_control_request request;
    assert(udl_build_standard_channel_request(&request));
    assert(request.request_type==0x40 && request.request==0x12 &&
           request.value==0 && request.index==0);
    const uint8_t channel[]={0x57,0xcd,0xdc,0xa7,0x1c,0x88,0x5e,0x15,
                             0x60,0xfe,0xc6,0x97,0x16,0x3d,0x47,0xf2};
    assert(!memcmp(request.payload,channel,sizeof channel));
    uint8_t pixels[8]={0x00,0xf8,0x00,0xf8,0x1f,0x00,0x1f,0x00};
    uint8_t out[64]={0}; size_t n=0; uint32_t next=0;
    assert(udl_encode_hline16(pixels,4,1,0x1234,out,sizeof out,&n,&next));
    assert(n==14 && next==0x123c);
    assert(out[0]==0xaf && out[1]==0x6b && out[2]==0 && out[3]==0x12 && out[4]==0x34);
    const uint8_t expected[]={0xaf,0x6b,0x00,0x12,0x34,0x04,0x01,0xf8,0x00,
                              0x01,0x01,0x00,0x1f,0x01};
    assert(!memcmp(out,expected,sizeof expected));
    assert(!udl_encode_hline16(pixels,4,0,0,out,sizeof out,&n,&next));
    assert(!udl_encode_hline16(pixels,4,1,0,out,6,&n,&next));
    assert(!udl_encode_hline16(pixels,256,1,0,out,sizeof out,&n,&next));
    uint8_t rgb[4]={0x00,0x00,0xff,0x00};
    assert(udl_encode_hline16(rgb,1,2,0,out,sizeof out,&n,&next));
    assert(out[0]==0xaf && out[1]==0x6b && out[5]==1 && out[6]==1);
    assert(out[7]==0xf8 && out[8]==0x00);
    assert(udl_encode_hline16(rgb,1,2,0x20,out,sizeof out,&n,&next));
    assert(out[2]==0x00 && out[3]==0x00 && out[4]==0x10 && next==0x24);
    assert(!udl_encode_hline16(pixels,1,1,UINT32_MAX-1,out,sizeof out,&n,&next));
    uint8_t descriptor[]={12,0x5f,1,0,10,0x00,0x02,4,0x00,0x00,0x10,0x00};
    struct udl_vendor_descriptor parsed;
    assert(udl_parse_vendor_descriptor(descriptor,sizeof descriptor,&parsed));
    assert(parsed.recognized && parsed.max_area_present && parsed.max_area==0x100000);
    uint8_t unknown[]={5,0x5f,1,0,3};
    assert(udl_parse_vendor_descriptor(unknown,sizeof unknown,&parsed));
    assert(parsed.recognized && !parsed.max_area_present);
    uint8_t foreign[]={5,0x00,0,0,3};
    assert(udl_parse_vendor_descriptor(foreign,sizeof foreign,&parsed));
    assert(!parsed.recognized);
    uint8_t truncated[]={8,0x5f,1,0,6,0x00,0x02,4};
    assert(!udl_parse_vendor_descriptor(truncated,sizeof truncated,&parsed));
    puts("UDL channel request, vendor descriptor, extended-RLE encoding and bounds passed");
    return 0;
}
