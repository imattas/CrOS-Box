#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tpm_engine.h"
#include "cr50.h"
#include "tpm_boot.h"
#include "cr50_spi.h"
#include "cr50_spi_regs.h"

static uint8_t reply[4096];
static size_t reply_size;
static struct cr50 device;
static struct cr50_spi_regs spi_regs;
static struct cr50_spi spi;
static bool spi_mode;
static unsigned spi_transactions;
static size_t largest_spi_write;
static uint32_t spi_address(uint8_t reg) {
    switch(reg){case 0:return 0;case 1:return 0x18;case 5:return 0x24;default:assert(false);return 0;}
}
static bool spi_transfer(uint8_t reg,const uint8_t *in,uint8_t *out,size_t size) {
    assert(size && size<=64 && (!!in != !!out));
    uint32_t address=spi_address(reg);
    /* Exercise the original driver's one-byte status controls. */
    if(in && reg==1){assert(size==4 && !in[1] && !in[2] && !in[3]);size=1;}
    uint8_t rx,header[]={(uint8_t)((out?0x80:0)|(size-1)),0xd4,(uint8_t)(address>>8),(uint8_t)address};
    if(!cr50_spi_select(&spi))return false;
    for(size_t i=0;i<4;i++)if(!cr50_spi_clock(&spi,header[i],&rx))return false;
    if(!cr50_spi_clock(&spi,0,&rx)||rx!=1)return false;
    for(size_t i=0;i<size;i++){
        if(!cr50_spi_clock(&spi,in?in[i]:0,&rx))return false;
        if(out)out[i]=rx;
    }
    if(!cr50_spi_release(&spi))return false;
    spi_transactions++;
    if(in && reg==5 && size>largest_spi_write)largest_spi_write=size;
    return true;
}
static bool register_read(uint8_t reg,uint8_t *out,size_t size) {
    return spi_mode?spi_transfer(reg,NULL,out,size):cr50_read(&device,reg,out,size);
}
static bool register_write(uint8_t reg,const uint8_t *in,size_t size) {
    return spi_mode?spi_transfer(reg,in,NULL,size):cr50_write(&device,reg,in,size);
}
static void attach_device(void) {
    cr50_init(&device,tpm_engine_execute,NULL);
    cr50_spi_regs_init(&spi_regs,&device);
    cr50_spi_init(&spi,cr50_spi_regs_read,cr50_spi_regs_write,&spi_regs);
    uint8_t request=2;
    assert(register_write(0,&request,1));
}
static uint32_t be32(const uint8_t *p)
{ return (uint32_t)p[0]<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[2]<<8 | p[3]; }
static void command_result(const uint8_t *cmd, size_t size,uint32_t expected)
{
    uint8_t ready[4] = {0x40}, go[4] = {0x20}, sts[4];
    assert(register_write(1, ready, 4));
    assert(register_write(1, ready, 4));
    for (size_t pos = 0; pos < size;) {
        size_t burst=spi_mode?63:62;
        size_t count = size - pos > burst ? burst : size - pos;
        assert(register_write(5, cmd + pos, count));
        pos += count;
    }
    assert(register_write(1, go, 4));
    reply_size = 0;
    while (true) {
        assert(register_read(1, sts, 4));
        if (!(sts[0] & 0x10)) break;
        size_t count = sts[1] | (size_t)sts[2] << 8;
        assert(count && count <= 63 && reply_size + count <= sizeof(reply));
        assert(register_read(5, reply + reply_size, count));
        reply_size += count;
    }
    assert(reply_size >= 10 && be32(reply+2) == reply_size);
    if (be32(reply+6)!=expected) fprintf(stderr, "TPM command %08x returned %08x\n", be32(cmd+6), be32(reply+6));
    assert(be32(reply+6) == expected);
}
static void command(const uint8_t *cmd,size_t size){command_result(cmd,size,0);}
static void startup(void)
{
    attach_device();
    const uint8_t cmd[] = {0x80,1,0,0,0,12,0,0,1,0x44,0,0};
    command(cmd, sizeof(cmd));
}
static void context_roundtrip(void)
{
    const uint8_t limits[] = {0x80,1,0,0,0,22,0,0,1,0x7a,0,0,0,6,0,0,1,0x1e,0,0,0,2};
    command(limits, sizeof(limits));
    assert(reply_size == 35 && be32(reply+15) == 2);
    assert(be32(reply+19) == 0x11e && be32(reply+23) == CR50_FIFO_SIZE);
    assert(be32(reply+27) == 0x11f && be32(reply+31) == CR50_FIFO_SIZE);
    const uint8_t primary[] = {0x80,2,0,0,0,67,0,0,1,0x31,0x40,0,0,1,
        0,0,0,9,0x40,0,0,9,0,0,0,0,0, 0,4,0,0,0,0,
        0,26,0,1,0,0x0b,0,3,0,0x72,0,0,0,6,0,0x80,0,0x43,0,0x10,8,0,0,0,0,0,0,0,
        0,0,0,0,0,0};
    command(primary, sizeof(primary));
    uint8_t save[14] = {0x80,1,0,0,0,14,0,0,1,0x62};
    memcpy(save+10, reply+10, 4);
    command(save, sizeof(save));
    assert(reply_size <= CR50_FIFO_SIZE);
    uint8_t load[CR50_FIFO_SIZE] = {0x80,1};
    size_t load_size = reply_size;
    memcpy(load+2, reply+2, 4);
    load[8] = 1; load[9] = 0x61;
    memcpy(load+10, reply+10, reply_size-10);
    save[9] = 0x65; /* FlushContext before restoring saved object. */
    command(save, sizeof(save));
    command(load, load_size);
    assert(reply_size == 14);
    puts("CreatePrimary/ContextSave/ContextLoad passed through Cr50");
}
static void owner(bool expected)
{
    const uint8_t cmd[] = {0x80,1,0,0,0,22,0,0,1,0x7a,0,0,0,6,0,0,2,0,0,0,0,1};
    command(cmd, sizeof(cmd));
    assert(reply_size == 27 && be32(reply+11) == 6 && be32(reply+15) == 1);
    assert(be32(reply+19) == 0x200 && !!(be32(reply+23)&1) == expected);
}
static void platform_enabled(bool expected)
{
    const uint8_t flags[] = {0x80,1,0,0,0,22,0,0,1,0x7a,0,0,0,6,0,0,2,1,0,0,0,1};
    command(flags, sizeof(flags));
    assert(reply_size == 27 && be32(reply+19) == 0x201);
    assert(!!(be32(reply+23)&1) == expected);
    assert((be32(reply+23)&6) == 6); /* owner/endorsement remain enabled */
}
static bool reject_handoff(void *ctx, const uint8_t *request, size_t request_size,
                           uint8_t *response, size_t *response_size)
{
    (void)request; (void)request_size;
    unsigned *calls = ctx;
    ++*calls;
    assert(*response_size >= 10);
    const uint8_t failure[] = {0x80,1,0,0,0,10,0,0,1,1}; /* TPM_RC_FAILURE fixture */
    memcpy(response, failure, sizeof(failure));
    *response_size = sizeof(failure);
    return true;
}
static void handoff(bool expected_owner)
{
    assert(!tpm_boot_os_handoff(NULL, NULL));
    unsigned calls = 0;
    assert(!tpm_boot_os_handoff(reject_handoff, &calls) && calls == 1);
    assert(tpm_engine_reset());
    startup(); platform_enabled(true);
    for (unsigned i = 0; i < 2; ++i) {
        assert(tpm_engine_reset());
        assert(tpm_boot_os_handoff(tpm_engine_execute, NULL));
        attach_device();
        platform_enabled(false);
        owner(expected_owner);
    }
    puts("TPM OS handoff disables only platform hierarchy after real Startup");
}
int main(int argc, char **argv)
{
    assert(argc == 2 || (argc==3 && !strcmp(argv[2],"--spi")));
    spi_mode=argc==3;
    bool create = !strcmp(argv[1], "create");
    assert(tpm_engine_open(L"state.tpm", create));
    startup();
    if (create) {
        owner(false);
        context_roundtrip();
        const uint8_t change[] = {0x80,2,0,0,0,32,0,0,1,0x29,0x40,0,0,1,
            0,0,0,9,0x40,0,0,9,0,0,0,0,0,0,3,'a','b','c'};
        command(change, sizeof(change));
        owner(true);
        assert(tpm_engine_reset());
        startup();
        owner(true);
        handoff(true);
    } else if (!strcmp(argv[1], "clear")) {
        owner(true); /* persisted across process exit */
        const uint8_t unauthorized[] = {0x80,2,0,0,0,29,0,0,1,0x29,0x40,0,0,1,
            0,0,0,9,0x40,0,0,9,0,0,0,0,0,0,0};
        command_result(unauthorized,sizeof(unauthorized),0x9a2);
        assert(reply_size == 10 && be32(reply+6) == 0x9a2); /* BAD_AUTH, session 1 */
        owner(true);
        const uint8_t clear[] = {0x80,2,0,0,0,27,0,0,1,0x26,0x40,0,0,0x0a,
            0,0,0,9,0x40,0,0,9,0,0,0,0,0};
        command(clear, sizeof(clear));
        owner(false);
        assert(tpm_engine_reset());
        startup();
        owner(false);
    } else { assert(!strcmp(argv[1], "verify")); owner(false); }
    const uint8_t shutdown[] = {0x80,1,0,0,0,12,0,0,1,0x45,0,0};
    command(shutdown, sizeof(shutdown));
    tpm_engine_close();
    if (!strcmp(argv[1], "verify")) {
        assert(!tpm_engine_open(L"state.tpm", true));
        assert(tpm_engine_open(L"state.tpm", false));
        startup(); owner(false);
        command(shutdown, sizeof(shutdown));
        tpm_engine_close();
        assert(tpm_engine_open(L"second.tpm", true));
        startup(); owner(false);
        handoff(false);
        command(shutdown, sizeof(shutdown));
        tpm_engine_close();
    }
    if(spi_mode){assert(spi_transactions);if(create)assert(largest_spi_write==63);}
    printf("TPM Windows engine %s lifecycle passed (%s, SPI transactions=%u, largest FIFO write=%zu)\n",
           argv[1],spi_mode?"SPI":"register",spi_transactions,largest_spi_write);
    return 0;
}
