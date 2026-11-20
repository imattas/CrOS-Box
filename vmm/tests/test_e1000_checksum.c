#include "e1000_checksum.h"
#include "e1000_receive.h"
#include "e1000_rx_dma.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t large[131073];
int main(void) {
    /* RFC 1071 section 3: sum DDF2, complemented checksum 220D. */
    const uint8_t rfc[]={0,1,0xf2,3,0xf4,0xf5,0xf6,0xf7};uint16_t value=0;
    assert(e1000_packet_checksum(rfc,sizeof rfc,0,&value) && value==0x220d);
    const uint8_t odd[]={0x12,0x34,0x56};
    assert(e1000_packet_checksum(odd,3,0,&value) && value==0x97cb);
    assert(e1000_packet_checksum(odd,3,1,&value) && value==0xcba9);
    const uint8_t carry[]={0xff,0xff,0,1};
    assert(e1000_packet_checksum(carry,4,0,&value) && value==0xfffe);
    memset(large,0xff,sizeof large);
    assert(e1000_packet_checksum(large,sizeof large,0,&value) && value==0x00ff);
    for(unsigned offset=0;offset<256;offset++) {
        assert(e1000_packet_checksum(large,1024,offset,&value));
        assert(value==((offset&1)?0x00ff:0));
    }
    memset(large,0,sizeof large);
    assert(e1000_packet_checksum(large,sizeof large,0,&value) && value==0xffff);
    value=0x7654;
    assert(!e1000_packet_checksum(NULL,8,0,&value) && value==0x7654);
    assert(!e1000_packet_checksum(rfc,0,0,&value) && value==0x7654);
    assert(!e1000_packet_checksum(rfc,8,8,&value) && value==0x7654);
    assert(!e1000_packet_checksum(rfc,8,9,&value) && value==0x7654);
    assert(!e1000_packet_checksum(large,sizeof large,256,&value) && value==0x7654);
    assert(!e1000_packet_checksum(rfc,8,0,NULL));
    /* Known suffix, representing retained bytes, changes the checksum. */
    uint8_t suffix[10];memcpy(suffix,rfc,8);suffix[8]=suffix[9]=0x22;
    assert(e1000_packet_checksum(suffix,10,0,&value) && value==0xffea);
    /* Real preparation -> checksum -> first descriptor, synthetic ingress. */
    struct e1000_filter filters;e1000_filter_power_on(&filters);
    struct e1000_receive_control control={.address={.unicast_promiscuous=true},
        .vlan_ethertype=0x8100,.vlan_strip=true};
    uint8_t packet[26]={2,0,0,0,0,1,2,0,0,0,0,2,0x81,0,0xa0,1,8,0};
    memcpy(packet+18,rfc,8);struct e1000_receive_prepared prepared;
    assert(e1000_receive_prepare(&filters,&control,packet,26,26,&prepared));
    assert(prepared.passes_filters && prepared.length==22 && prepared.vlan_present);
    assert(e1000_packet_checksum(packet,prepared.length,14,&value) && value==0x220d);
    uint8_t ram[2048]={0};ram[128]=1;ram[129]=2; /* buffer GPA 513 */
    struct guest_memory memory={ram,sizeof ram};
    struct e1000_rx_ring ring={128,128,256,0,1};
    struct e1000_rx_metadata metadata={value,prepared.vlan_tci,0x0c,0};
    assert(e1000_rx_dma(&memory,&ring,true,true,packet,prepared.length,&metadata));
    assert(!memcmp(ram+513,packet,prepared.length));
    assert(ram[138]==0x0d && ram[139]==0x22 && ram[140]==0x0f);
    puts("E1000 packet checksum: RFC vector, odd offsets, carry bounds and preparation-to-DMA passed");
}
