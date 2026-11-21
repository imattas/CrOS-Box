"""Run pinned original stolen-memory discovery against explicit PCI fixtures.

Host source execution only. Fixture encodings are not hardware validity claims.
E820 services record requests; no guest memory map is changed.
"""
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[2]
PINS={
    'early-quirks.c':'1f0c69a3a2e0ac0351211f501a724cbdd4e43676ee214c2921dd30d51a73c590',
    'i915_drm.h':'5841afcac1186f52221da2d85efd29dc59591a7ccef98041ec600c0ff97dea5d',
}
EVE_PINS={
    'early-quirks.c':'fea82696baa868365e811c71f0f4b14913d6b34d1b72f2cf03549ec7a76048cf',
    'i915_drm.h':'1ab864d6ac8716f512e7db5333cdbb2653c08276ff952c7c3848a9d78075a5c0',
}

def run(configured_owner=False, profile='hatch'):
    if profile not in ('hatch','eve'):
        raise ValueError('Unsupported source profile')
    pins=PINS if profile=='hatch' else EVE_PINS
    revision='a4b7ca125cbd' if profile=='hatch' else 'ca5ac6161115'
    sources={}
    for name,pin in pins.items():
        raw=(ROOT/'downloads'/(profile+'-'+name)).read_bytes()
        if hashlib.sha256(raw).hexdigest()!=pin:raise ValueError('Unexpected source: '+name)
        sources[name]=raw.decode('utf-8')
    source=sources['early-quirks.c'];header=sources['i915_drm.h']
    if profile=='eve' and 'INTEL_KBL_IDS(&gen9_early_ops)' not in source:
        raise ValueError('Unexpected Eve early-discovery dispatch')
    def function(prefix):
        start=source.index(prefix)
        return source[start:source.index('\n}',start)+2]
    bodies='\n'.join(function(n) for n in [
        'static resource_size_t __init gen3_stolen_base(',
        'static resource_size_t __init gen9_stolen_size(',
        'static void __init\nintel_graphics_stolen('])
    symbols=['SNB_GMCH_CTRL','BDW_GMCH_GMS_SHIFT','BDW_GMCH_GMS_MASK','INTEL_BSM','INTEL_BSM_MASK']
    definitions='\n'.join(next(l for l in header.splitlines()
                               if l.startswith('#define') and l.split()[1]==n) for n in symbols)
    shim=r'''
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t resource_size_t;
#define __init
#define MB(n) ((uint64_t)(n)*1024*1024)
#define KERN_INFO ""
#define printk(...) ((void)0)
#define E820_TYPE_RESERVED 2
struct intel_early_ops {
    resource_size_t (*stolen_size)(int,int,int);
    resource_size_t (*stolen_base)(int,int,int,resource_size_t);
};
static struct {uint64_t start,end;} intel_graphics_stolen_res;
static unsigned ggc,bsm,reads,adds,updates;
static void *e820_table;
#ifdef CONFIGURED_OWNER
#include "cml_igd_memory.h"
static struct cml_igd_memory memory;
#endif
static u16 read_pci_config_16(int bus,int slot,int func,unsigned reg) {
    assert(bus==0 && slot==2 && func==0 && reg==0x50 && reads==0);
    reads++;
#ifdef CONFIGURED_OWNER
    uint32_t value;assert(cml_igd_memory_read(&memory,true,reg,2,&value));return (u16)value;
#else
    return (u16)ggc;
#endif
}
static u32 read_pci_config(int bus,int slot,int func,unsigned reg) {
    assert(bus==0 && slot==2 && func==0 && reg==0x5c && reads==1);
    reads++;
#ifdef CONFIGURED_OWNER
    uint32_t value;assert(cml_igd_memory_read(&memory,true,reg,4,&value));return value;
#else
    return bsm;
#endif
}
static void e820__range_add(uint64_t base,uint64_t size,unsigned type) {
    assert(reads==2 && adds==0 && type==2);
    assert(base==intel_graphics_stolen_res.start && base+size-1==intel_graphics_stolen_res.end);
    adds++;
}
static void e820__update_table(void *table) {
    assert(table==e820_table && adds==1 && updates==0);updates++;
}
'''
    main=r'''
int main(void) {
    const struct intel_early_ops ops={gen9_stolen_size,gen3_stolen_base};
#ifdef CONFIGURED_OWNER
    for(unsigned field=1;field<=2;field++)for(unsigned table=1;table<=3;table++) {
        ggc=(field<<8)|(table<<6);bsm=0xc0000000-field*MB(32);
        assert(cml_igd_memory_configure(&memory,(uint16_t)ggc,0xc0000000,bsm,
                                       bsm-(1u<<table)*MB(1),0x100000000ULL));
        reads=adds=updates=0;intel_graphics_stolen_res.start=11;intel_graphics_stolen_res.end=22;
        intel_graphics_stolen(0,2,0,&ops);
        assert(reads==2 && adds==1 && updates==1);
        assert(intel_graphics_stolen_res.start==bsm && intel_graphics_stolen_res.end==0xbfffffff);
        printf("%u %u %llu %llu %u\n",field,table,
               (unsigned long long)intel_graphics_stolen_res.start,
               (unsigned long long)intel_graphics_stolen_res.end,adds);
    }
#else
    for(unsigned field=0;field<256;field++)for(unsigned basecase=0;basecase<2;basecase++) {
        ggc=(field<<8)|0xc7;bsm=basecase?0x800abcde:0xabcde;
        reads=adds=updates=0;intel_graphics_stolen_res.start=11;intel_graphics_stolen_res.end=22;
        intel_graphics_stolen(0,2,0,&ops);
        assert(reads==2);
        uint64_t size=field<240?field*MB(32):(field-239)*MB(4);
        if(!size || !basecase) {
            assert(!adds && !updates && intel_graphics_stolen_res.start==11 && intel_graphics_stolen_res.end==22);
        } else {
            assert(adds==1 && updates==1 && intel_graphics_stolen_res.start==0x80000000ULL);
            assert(intel_graphics_stolen_res.end==0x80000000ULL+size-1);
        }
        printf("%u %u %llu %llu %u\n",field,basecase,
               (unsigned long long)intel_graphics_stolen_res.start,
               (unsigned long long)intel_graphics_stolen_res.end,adds);
    }
#endif
}
'''
    with tempfile.TemporaryDirectory(prefix='cros-stolen-') as temp:
        src,exe=Path(temp)/'probe.c',Path(temp)/'probe.exe'
        src.write_text(shim+definitions+'\n'+bodies+main,encoding='utf-8')
        owner_args=['-DCONFIGURED_OWNER','-I'+str(ROOT/'vmm/include'),
                    str(ROOT/'vmm/src/cml_igd_memory.c')] if configured_owner else []
        subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra','-Werror',
                        '-Wno-unused-parameter',str(src),*owner_args,'-o',str(exe)],check=True)
        output=subprocess.run([str(exe)],check=True,capture_output=True,text=True,timeout=10).stdout
    rows=[list(map(int,l.split())) for l in output.splitlines()]
    if len(rows)!=(6 if configured_owner else 512):raise AssertionError('Missing fixture cases')
    return dict(scope=__doc__.strip(),revision=revision,source_sha256=pins,
                configured_owner=configured_owner,
                cases_passed=len(rows),representative_cases=rows if configured_owner else [r for r in rows if r[0] in [0,1,5,239,240,254,255]],
                columns=['gms','ggms' if configured_owner else 'nonzero_base','resource_start','resource_end','e820_add_calls'])

if __name__=='__main__':print(json.dumps(run(),indent=2))
