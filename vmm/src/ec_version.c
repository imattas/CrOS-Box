#include "ec_version.h"
#include <string.h>
static uint32_t get32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static bool overlaps(const void *a,size_t an,const void *b,size_t bn){
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x<=y?y-x<an:x-y<bn;
}
bool ec_version_load_ro(struct ec_version *v,const uint8_t *flash,size_t size){
    if(!v||!flash||size!=0x80000||overlaps(v,sizeof *v,flash,size))return false;
    /* Supported Eve NPCX header: other SPI modes or enabled CRC require their
     * own implementation, not an unconditional successful image load. */
    if(get32(flash)!=0x2a3b4d5e||flash[4]!=0xe1||flash[5]!=0x54||
       flash[6]!=4||flash[7]!=3||flash[8]||get32(flash+9)!=0x10088000||flash[29]!=0xf)return false;
    uint32_t entry=get32(flash+13),length=get32(flash+25);
    if(length<0x170||length>sizeof v->program||(length&15)||!(entry&1)||
       (entry&~1u)<0x10088000||(entry&~1u)-0x10088000>=length||
       get32(flash+0x44)!=entry)return false;
    memcpy(v->program,flash+0x40,length);
    v->flash=flash;v->flash_size=size;v->loaded=length;v->entry=entry;v->image=1;
    return true;
}
bool ec_version_command(void *ctx,uint16_t cmd,uint8_t version,const uint8_t *params,size_t n,struct ec_packet_reply *reply){
    const struct ec_version *v=ctx;
    if(!v||!reply||cmd!=2||(!params&&n)||n>EC_PACKET_DATA_MAX)return false;
    struct ec_packet_reply out=*reply;out.result=0;out.size=0;
    if(version)out.result=6;
    else{
        if(!v->flash||v->flash_size!=0x80000||v->loaded<0x170||v->loaded>sizeof v->program||
           (v->image!=1&&v->image!=2))return false;
        const uint8_t *resident=v->program+0x140;
        for(unsigned image=1;image<=2;image++){
            const uint8_t *data=image==v->image?resident:v->flash+(image==1?0x180:0x40140);
            size_t count=0;
            if(image==v->image||(get32(data)==get32(resident)&&get32(data+44)==get32(resident+44))){
                while(count<31&&data[4+count]){out.data[(image-1)*32+count]=data[4+count];count++;}
            }
            out.data[(image-1)*32+count]=0;
        }
        out.data[96]=(uint8_t)v->image;out.data[97]=out.data[98]=out.data[99]=0;out.size=100;
    }
    *reply=out;return true;
}
