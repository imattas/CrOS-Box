#include "pci_memory_bar.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    struct pci_memory_bar b;uint32_t v=99;uint64_t offset=99;
    assert(pci_memory_bar_init(&b,0x80000,0xe1000000,false,false));
    assert(pci_memory_bar_read(&b,0,4,&v) && v==0xe1000000);
    assert(pci_memory_bar_write(&b,0,4,0xffffffff));
    assert(pci_memory_bar_read(&b,0,4,&v) && v==0xfff80000);
    assert(pci_memory_bar_write(&b,0,4,0xe200000f));
    assert(pci_memory_bar_read(&b,0,4,&v) && v==0xe2000000);
    assert(!pci_memory_bar_translate(&b,false,0xe2000000,4,&offset) && offset==99);
    assert(pci_memory_bar_translate(&b,true,0xe207fffc,4,&offset) && offset==0x7fffc);
    offset=99;
    assert(!pci_memory_bar_translate(&b,true,0xe207fffd,4,&offset) && offset==99);
    assert(!pci_memory_bar_translate(&b,true,0xe1ffffff,1,&offset));
    assert(!pci_memory_bar_translate(&b,true,UINT64_MAX,8,&offset));
    assert(pci_memory_bar_init(&b,0x1000000,0x120000000ULL,true,true));
    assert(pci_memory_bar_read(&b,0,4,&v) && v==0x2000000c);
    assert(pci_memory_bar_read(&b,4,4,&v) && v==1);
    /* Linux disables memory decoding while writing/sizing both halves. */
    assert(pci_memory_bar_write(&b,0,4,0xffffffff));
    assert(pci_memory_bar_write(&b,4,4,0xffffffff));
    assert(pci_memory_bar_read(&b,0,4,&v) && v==0xff00000c);
    assert(pci_memory_bar_read(&b,4,4,&v) && v==0xffffffff);
    assert(pci_memory_bar_write(&b,0,4,0x20000000));
    assert(pci_memory_bar_write(&b,4,4,2));
    assert(pci_memory_bar_translate(&b,true,0x220000010ULL,4,&offset) && offset==16);
    assert(pci_memory_bar_write(&b,7,1,1));
    assert(pci_memory_bar_read(&b,4,4,&v) && v==0x01000002);
    assert(pci_memory_bar_write(&b,6,2,0));
    assert(pci_memory_bar_read(&b,4,4,&v) && v==2);
    assert(pci_memory_bar_read(&b,0,1,&v) && v==12);
    struct pci_memory_bar saved=b;v=99;
    assert(!pci_memory_bar_write(&b,3,2,0));
    assert(!pci_memory_bar_write(&b,0,1,256));
    assert(!pci_memory_bar_read(&b,8,4,&v) && v==99);
    assert(!pci_memory_bar_read(&b,0,4,NULL));
    assert(!pci_memory_bar_init(&b,0x3000,0,true,false));
    assert(!pci_memory_bar_init(&b,8,0,true,false));
    assert(!pci_memory_bar_init(&b,0x1000,1,true,false));
    assert(!pci_memory_bar_init(&b,0x1000,0x100000000ULL,false,false));
    assert(!memcmp(&saved,&b,sizeof b));
    assert(!pci_memory_bar_init(&b,0x100000000ULL,0,false,false));
    assert(!memcmp(&saved,&b,sizeof b));
    assert(pci_memory_bar_init(&b,0x80000000,0x80000000,false,false));
    assert(pci_memory_bar_write(&b,0,4,UINT32_MAX));
    assert(pci_memory_bar_read(&b,0,4,&v) && v==0x80000000);
    puts("PCI memory BAR tests passed");return 0;
}
