#include "cr50_spi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct endpoint { uint8_t bytes[64]; unsigned reads,writes; bool fail; };
static bool read_reg(void *p,uint32_t reg,uint8_t *b,size_t n) {
    struct endpoint *e=p;
    if(e->fail || reg!=0x24 || n>64)return false;
    memcpy(b,e->bytes,n);e->reads++;return true;
}
static bool write_reg(void *p,uint32_t reg,const uint8_t *b,size_t n) {
    struct endpoint *e=p;
    if(e->fail || reg!=0x24 || n>64)return false;
    memcpy(e->bytes,b,n);e->writes++;return true;
}
static void header(struct cr50_spi *s,bool read,size_t n) {
    uint8_t h[]={ (uint8_t)((read?0x80:0)|(n-1)),0xd4,0,0x24 },out;
    assert(cr50_spi_select(s));
    for(size_t i=0;i<4;i++){assert(cr50_spi_clock(s,h[i],&out));assert(!(out&1));}
}
int main(void) {
    struct endpoint e={0};struct cr50_spi s;uint8_t out=0xee;
    cr50_spi_init(&s,read_reg,write_reg,&e);
    assert(!cr50_spi_clock(&s,0,&out));assert(out==0xee);
    assert(!cr50_spi_release(&s));
    for(size_t n=1;n<=64;n++) {
        header(&s,false,n);
        assert(cr50_spi_clock(&s,0,&out)&&out==1);
        for(size_t i=0;i<n;i++)assert(cr50_spi_clock(&s,(uint8_t)(i+n),&out));
        assert(e.writes==n-1);assert(cr50_spi_release(&s));assert(e.writes==n);
        header(&s,true,n);assert(e.reads==n);
        assert(cr50_spi_clock(&s,0,&out)&&out==1);
        for(size_t i=0;i<n;i++){assert(cr50_spi_clock(&s,0,&out));assert(out==(uint8_t)(i+n));}
        assert(cr50_spi_release(&s));
    }
    header(&s,false,2);assert(cr50_spi_clock(&s,0,&out));
    assert(cr50_spi_clock(&s,0xff,&out));assert(!cr50_spi_release(&s));assert(e.writes==64);
    header(&s,true,2);assert(!cr50_spi_release(&s));assert(e.reads==65);
    assert(cr50_spi_select(&s));assert(!cr50_spi_select(&s));assert(cr50_spi_release(&s));
    assert(cr50_spi_select(&s));assert(cr50_spi_clock(&s,0,&out));assert(!cr50_spi_release(&s));
    header(&s,false,1);assert(cr50_spi_clock(&s,0,&out));assert(cr50_spi_clock(&s,1,&out));
    assert(!cr50_spi_clock(&s,2,&out));assert(!cr50_spi_release(&s));assert(e.writes==64);
    e.fail=true;
    header(&s,false,1);assert(cr50_spi_clock(&s,0,&out));assert(cr50_spi_clock(&s,1,&out));
    assert(!cr50_spi_release(&s));assert(e.writes==64);
    assert(cr50_spi_select(&s));
    assert(cr50_spi_clock(&s,0x80,&out));assert(cr50_spi_clock(&s,0xd4,&out));
    assert(cr50_spi_clock(&s,0,&out));assert(!cr50_spi_clock(&s,0x24,&out));
    assert(!cr50_spi_release(&s));assert(e.reads==65);
    e.fail=false;
    assert(cr50_spi_select(&s));assert(!cr50_spi_clock(&s,0,NULL));assert(!cr50_spi_release(&s));
    /* Reset framing must never reset or commit endpoint state. */
    header(&s,false,1);cr50_spi_init(&s,read_reg,write_reg,&e);
    assert(e.writes==64);assert(!cr50_spi_release(&s));
    const uint32_t bad[]={0,0xd3ffff,0xd41000,0xffffff,0xd40025};
    for(size_t i=0;i<sizeof bad/sizeof bad[0];i++) {
        assert(cr50_spi_select(&s));assert(cr50_spi_clock(&s,0x80,&out));
        assert(cr50_spi_clock(&s,(uint8_t)(bad[i]>>16),&out));
        assert(cr50_spi_clock(&s,(uint8_t)(bad[i]>>8),&out));
        out=0xee;assert(!cr50_spi_clock(&s,(uint8_t)bad[i],&out));
        assert(out==0xee);assert(!cr50_spi_clock(&s,0,&out));assert(!cr50_spi_release(&s));
    }
    /* Header bit 6 is ignored by the pinned firmware decoder. */
    assert(cr50_spi_select(&s));assert(cr50_spi_clock(&s,0xc0,&out));
    assert(cr50_spi_clock(&s,0xd4,&out));assert(cr50_spi_clock(&s,0,&out));
    uint8_t snapshot=e.bytes[0];assert(cr50_spi_clock(&s,0x24,&out));
    e.bytes[0]^=0xff;
    assert(cr50_spi_clock(&s,0,&out)&&out==1);
    assert(cr50_spi_clock(&s,0,&out)&&out==snapshot);assert(cr50_spi_release(&s));
    cr50_spi_init(&s,NULL,NULL,NULL);
    assert(cr50_spi_select(&s));assert(cr50_spi_clock(&s,0,&out));
    assert(cr50_spi_clock(&s,0xd4,&out));assert(cr50_spi_clock(&s,0,&out));
    assert(!cr50_spi_clock(&s,0x24,&out));assert(!cr50_spi_release(&s));
    puts("Cr50 SPI framing, register effects, boundaries and explicit failures passed");
}
