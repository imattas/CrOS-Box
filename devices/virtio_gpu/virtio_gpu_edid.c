#include "virtio_gpu_edid.h"
#include <string.h>

static void put16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }

bool virtio_gpu_virtual_edid_1024x768(uint8_t out[128]) {
    if (!out) return false;
    memset(out, 0, 128);
    static const uint8_t header[8] = {0x00,0xff,0xff,0xff,0xff,0xff,0xff,0x00};
    memcpy(out, header, sizeof header);
    /* Manufacturer "CRS", product 1, serial 1, week 1, year 2026. */
    put16(out+8, (uint16_t)((3u<<10)|(18u<<5)|19u));
    put16(out+10, 1); out[12]=1; out[13]=0; out[14]=0; out[15]=0;
    out[16]=1; out[17]=36; out[18]=1; out[19]=4;
    out[20]=0x80; out[21]=0x78; out[22]=0x0a;
    /* 1024x768 @ 60 Hz standard timing, 4:3. */
    out[38]=0x61; out[39]=0x40;
    /* 65 MHz, 1024x768 active, 320x38 blanking, standard sync. */
    put16(out+54, 6500);
    out[56]=0x00; out[57]=0x40; out[58]=0x14;
    out[59]=0x00; out[60]=0x26; out[61]=0x03;
    out[62]=24; out[63]=136; out[64]=0;
    out[65]=3; out[66]=6; out[67]=0;
    out[68]=0x36; out[69]=0xaa; out[70]=0; out[71]=0;
    out[72]=0x1a;
    /* Monitor-name descriptor. */
    out[90]=0; out[91]=0; out[92]=0; out[93]=0xfc; out[94]=0;
    /* EDID text descriptors have 13 bytes for text, including the LF
     * terminator. Keep the name inside this 18-byte descriptor. */
    memcpy(out+95, "CrOS-Box Vir", 12);
    out[107]=0x0a;
    /* The next descriptor slot is unused (tag 0x10). */
    out[111]=0x10;
    out[126]=0;
    uint8_t sum=0; for (unsigned i=0;i<127;i++) sum=(uint8_t)(sum+out[i]);
    out[127]=(uint8_t)(0u-sum);
    return true;
}
