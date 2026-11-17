#include "spi_nor.h"
#include <stdlib.h>
#include <string.h>

void spi_nor_init(struct spi_nor *n,uint8_t *bytes,spi_nor_commit commit,void *context) {
    *n=(struct spi_nor){.bytes=bytes,.commit=commit,.context=context};
}
static bool persist(struct spi_nor *n,size_t start,const uint8_t *data,size_t count) {
    if(!n->write_enable || !n->commit)return false;
    n->busy=true;
    bool ok=n->commit(n->context,start,data,count);
    if(ok){memcpy(n->bytes+start,data,count);n->write_enable=false;}
    else n->backing_fault=true; /* Host storage may have been partially written. */
    n->busy=false;
    return ok;
}
bool spi_nor_transfer(void *context,uint8_t opcode,const uint8_t *tx,size_t nt,uint8_t *rx,size_t nr) {
    struct spi_nor *n=context;
    if(!n||!n->bytes||n->backing_fault||(nt&&!tx)||(nr&&!rx))return false;
    if(opcode==5 && !nt) {
        if(nr)memset(rx,(n->write_enable?2:0)|(n->busy?1:0),nr);
        return true;
    }
    if(n->busy)return false;
    if(opcode==6 || opcode==4) {
        if(nt||nr)return false;
        n->write_enable=opcode==6;return true;
    }
    if(opcode==3 || opcode==0x0b) {
        if(nt!=(opcode==3?3u:4u))return false;
        size_t addr=((size_t)tx[0]<<16)|((size_t)tx[1]<<8)|tx[2];
        for(size_t i=0;i<nr;i++)rx[i]=n->bytes[(addr+i)%SPI_NOR_SIZE];
        return true;
    }
    if(opcode==2) {
        if(nt<4 || nt>259 || nr || !n->write_enable || !n->commit)return false;
        size_t addr=((size_t)tx[0]<<16)|((size_t)tx[1]<<8)|tx[2];
        size_t page=addr&~(size_t)255;uint8_t data[256];
        memcpy(data,n->bytes+page,sizeof data);
        for(size_t i=3;i<nt;i++)data[(addr+i-3)&255]&=tx[i];
        return persist(n,page,data,sizeof data);
    }
    size_t erase=0,start=0;
    switch(opcode) {
    case 0x20:erase=4096;break;
    case 0x52:erase=32768;break;
    case 0xd8:erase=65536;break;
    case 0x60:case 0xc7:erase=SPI_NOR_SIZE;break;
    default:return false;
    }
    if(nr || !n->write_enable || !n->commit)return false;
    if(erase==SPI_NOR_SIZE){if(nt)return false;}
    else {
        if(nt!=3)return false;
        start=(((size_t)tx[0]<<16)|((size_t)tx[1]<<8)|tx[2])&~(erase-1);
    }
    uint8_t *data=malloc(erase);if(!data)return false;
    memset(data,0xff,erase);bool ok=persist(n,start,data,erase);free(data);return ok;
}
