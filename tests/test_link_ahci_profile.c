#include "link_ahci_profile.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void){
    assert(link_ahci_bdf_selected(LINK_AHCI_PCI_BDF));
    assert(link_ahci_bdf_selected(LINK_AHCI_PCI_BDF|0x20)); /* BAR0 register select is masked. */
    assert(!link_ahci_bdf_selected(0x80000200));
    assert(!link_ahci_bdf_selected(0x8000fb00));

    FILE *file=tmpfile();assert(file);uint8_t sector[512]={0};
    assert(fwrite(sector,1,sizeof sector,file)==sizeof sector && !fflush(file));
    struct disk_backend backend={fileno(file),sizeof sector,false};struct ata_device disk={0};
    assert(ata_device_init(&disk,&backend));
    struct guest_memory memory={calloc(1,4096),4096};assert(memory.data);
    struct ahci_receive receive={.slot=32,.tfd=0x7f};struct ahci_engine engine={0};
    assert(ahci_engine_init(&engine,&receive,&memory,&disk,1));
    uint32_t *sources[32]={&receive.interrupt_status},masks[32]={0x7dc0007f};
    struct ahci_interrupt irq={0};assert(ahci_interrupt_init(&irq,1,sources,masks));
    struct ahci_port port={&engine,&irq,0},*ports[32]={&port};struct ahci_hba hba={0};
    assert(ahci_hba_init(&hba,&irq,ports));struct ahci_pci pci={0};
    assert(ahci_pci_init(&pci,&hba,0x1000,0xd3000000));

    struct ahci_pci_read r=link_ahci_config_read(&pci,0,4);
    assert(r.status==AHCI_PCI_OK && r.value==((uint32_t)LINK_AHCI_VENDOR_ID|((uint32_t)LINK_AHCI_DEVICE_ID<<16)));
    r=link_ahci_config_read(&pci,0,2);assert(r.status==AHCI_PCI_OK && r.value==LINK_AHCI_VENDOR_ID);
    r=link_ahci_config_read(&pci,2,2);assert(r.status==AHCI_PCI_OK && r.value==LINK_AHCI_DEVICE_ID);
    r=link_ahci_config_read(&pci,0,1);assert(r.status==AHCI_PCI_OK && r.value==0x86);
    r=link_ahci_config_read(&pci,2,1);assert(r.status==AHCI_PCI_OK && r.value==0x03);
    assert(link_ahci_config_write(&pci,0,4,UINT32_MAX)==AHCI_PCI_OK);
    assert(link_ahci_config_read(&pci,0,4).value==((uint32_t)LINK_AHCI_VENDOR_ID|((uint32_t)LINK_AHCI_DEVICE_ID<<16)));
    r=link_ahci_config_read(&pci,9,1);assert(r.status==AHCI_PCI_OK && r.value==1);
    r=link_ahci_config_read(&pci,10,1);assert(r.status==AHCI_PCI_OK && r.value==6);
    r=link_ahci_config_read(&pci,11,1);assert(r.status==AHCI_PCI_OK && r.value==1);
    r=link_ahci_config_read(&pci,10,2);assert(r.status==AHCI_PCI_OK && r.value==0x0106);
    assert(link_ahci_config_write(&pci,10,2,0)==AHCI_PCI_OK);
    assert(link_ahci_config_read(&pci,10,2).value==0x0106);
    assert(link_ahci_config_read(&pci,8,1).status==AHCI_PCI_UNSUPPORTED); /* Unknown RID. */
    assert(link_ahci_config_read(&pci,8,4).status==AHCI_PCI_UNSUPPORTED); /* Includes unknown RID. */
    assert(link_ahci_config_read(&pci,9,2).status==AHCI_PCI_UNSUPPORTED); /* Misaligned. */
    assert(link_ahci_config_read(&pci,11,2).status==AHCI_PCI_UNSUPPORTED); /* Crosses profile boundary. */
    assert(link_ahci_config_read(&pci,UINT32_MAX,1).status!=AHCI_PCI_OK);
    assert(link_ahci_config_write(&pci,UINT32_MAX,1,0)!=AHCI_PCI_OK);
    assert(link_ahci_config_read(&pci,0x24,4).status==AHCI_PCI_OK);

    free(memory.data);fclose(file);
    puts("Link AHCI PCI profile: observed ID/BDF/class bytes and unknown revision stops passed");
    return 0;
}
