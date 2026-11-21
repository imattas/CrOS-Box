"""Trace pinned original IDMA control functions against explicit MMIO fixtures.

This compiles source functions on the host, not original guest instructions.
MMIO reads, delays and containing Linux types are test shims; their outputs
must not be treated as evidence of physical register behavior.
"""
import json
from pathlib import Path
import subprocess
import tempfile

from trace_hatch_idma_descriptors import checked_source, function, PINS


def run():
    source, header = checked_source('idma64.c'), checked_source('idma64.h')
    names = ['idma64_off', 'idma64_on', 'idma64_chan_init',
             'idma64_chan_stop', 'idma64_chan_start',
             'idma64_chan_deactivate', 'idma64_chan_activate']
    bodies = '\n'.join(function(source, name) for name in names)
    defines = '\n'.join(line for line in header.splitlines()
                        if line.startswith('#define IDMA64'))
    helpers = header[header.index('#define channel_set_bit'):
                     header.index('static inline u32 idma64c_readl')]
    shim = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
typedef uint32_t u32;
typedef uint64_t u64;
struct idma64 { unsigned all_chan_mask; };
struct idma64_hw_desc { u64 llp; };
struct idma64_desc { struct idma64_hw_desc *hw; };
struct idma64_chan { unsigned mask, base; struct idma64_desc *desc; };
static unsigned cfg, global_cfg, polls, limit, delays;
static bool polling;
static void gw(unsigned off,u32 value) {
    printf("GW %u %u\n",off,value);
    if(off==0x398) global_cfg=value;
}
static u32 gr(unsigned off) {
    printf("GR %u %u\n",off,global_cfg); return global_cfg;
}
static void cw(struct idma64_chan *c,unsigned off,u32 value) {
    printf("CW %u %u\n",c->base+off,value);
    if(off==0x40) { cfg=value & ~0x200u; polling=!!(value&0x100); }
}
static u32 cr(struct idma64_chan *c,unsigned off) {
    if(polling) ++polls;
    u32 value=cfg | ((limit==0 || (polling && polls>=limit))?0x200:0);
    printf("CR %u %u\n",c->base+off,value); return value;
}
static void cq(struct idma64_chan *c,unsigned off,u64 value) {
    cw(c,off,(u32)value); cw(c,off+4,(u32)(value>>32));
}
#define dma_writel(d,reg,value) ((void)(d),gw(IDMA64_##reg,(value)))
#define dma_readl(d,reg) ((void)(d),gr(IDMA64_##reg))
#define channel_writel(c,reg,value) cw(c,IDMA64_CH_##reg,(value))
#define channel_writeq(c,reg,value) cq(c,IDMA64_CH_##reg,(value))
#define channel_readl(c,reg) cr(c,IDMA64_CH_##reg)
#define cpu_relax() ((void)0)
#define udelay(us) ((void)(us),++delays)
'''
    main = r'''
int main(void) {
    for(unsigned channel=0;channel<2;++channel) {
        for(unsigned scenario=0;scenario<4;++scenario) {
            printf("BEGIN %u %u\n",channel,scenario);
            struct idma64 device={3};
            struct idma64_hw_desc hw={0x100002028ULL};
            struct idma64_desc desc={&hw};
            struct idma64_chan chan={1u<<channel,0x58*channel,&desc};
            cfg=global_cfg=polls=delays=0; polling=false;
            limit=scenario<2?0:scenario==2?2:1000;
            idma64_off(&device);
            idma64_chan_init(&device,&chan);
            idma64_chan_start(&device,&chan);
            idma64_chan_deactivate(&chan,scenario!=0);
            printf("POLL %u %u\n",polls,delays);
            if(scenario==0) idma64_chan_activate(&chan);
            else idma64_chan_stop(&device,&chan);
        }
    }
    return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='cros-idma-controls-') as temp:
        src, exe = Path(temp)/'probe.c', Path(temp)/'probe.exe'
        src.write_text(shim+defines+'\n'+helpers+bodies+main,encoding='utf-8')
        subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror',
                        str(src),'-o',str(exe)],check=True,capture_output=True)
        output=subprocess.run([str(exe)],check=True,capture_output=True,
                              text=True,timeout=10).stdout
    cases=[]
    for line in output.splitlines():
        op,a,b=line.split(); a,b=int(a),int(b)
        if op=='BEGIN':
            case=dict(channel=a,scenario=b,global_writes=[],channel_writes=[],
                      global_reads=[],channel_reads=[])
            cases.append(case)
        elif op=='POLL':case.update(polls=a,delay_calls=b)
        else:
            key={'GW':'global_writes','CW':'channel_writes',
                 'GR':'global_reads','CR':'channel_reads'}[op]
            case[key].append([hex(a),hex(b)])
    assert len(cases)==8
    for c in cases:
        ch,sc=c['channel'],c['scenario']; base=0x58*ch; mask=1<<ch
        gw=[[int(a,16),int(b,16)] for a,b in c['global_writes']]
        cw=[[int(a,16)-base,int(b,16)] for a,b in c['channel_writes']]
        assert gw[:6]==[[0x398,0]]+[[a,0x300] for a in [0x310,0x318,0x320,0x328,0x330]]
        assert gw[6:10]==[[0x310,mask*0x101],[0x330,mask*0x101],
                          [0x398,1],[0x3a0,mask*0x101]]
        assert cw[:10]==[[0x40,3],[0x44,1],[0,0],[4,0],[8,0],[12,0],
                         [0x1c,0x1ffff],[0x18,0x18000000],[0x10,0x2028],[0x14,1]]
        assert c['polls']==c['delay_calls']==[1,1,2,100][sc]
        assert cw[10]==[0x40,[0x303,0x703,0x503,0x503][sc]]
        if sc==0:
            assert cw[11:]==[[0x40,0x203]] and len(gw)==10
        else:
            assert len(cw)==11 and gw[10:]==[[0x3a0,mask<<8]]
        reads=[int(v,16) for _,v in c['channel_reads']]
        if sc==3:assert all(not(v&0x200) for v in reads)
        else:assert reads[-1]&0x200
    # Preserve every observed read and its count without 100 identical rows.
    for c in cases:
        runs=[]
        for address,value in c.pop('channel_reads'):
            if runs and runs[-1]['address']==address and runs[-1]['value']==value:
                runs[-1]['count']+=1
            else:runs.append(dict(address=address,value=value,count=1))
        c['channel_read_runs']=runs
    return dict(scope='Original source control functions on host; MMIO/FIFO state is a synthetic fixture, not hardware or guest evidence',
                kernel_revision='a4b7ca125cbd',source_sha256=PINS,
                functions=names,
                scenarios=['pause then resume, FIFO already empty','drain then disable, FIFO already empty',
                           'drain then disable, FIFO empty on second poll','drain timeout then disable, FIFO never empty'],
                fixture='CFG global writes read back; CFG_LO read-only FIFO_EMPTY is synthesized from scenario poll count; delays counted, no actual sleep; 64-bit writes split low/high by shim',
                results=cases)


if __name__=='__main__':
    print(json.dumps(run(),indent=2))
