"""Execute pinned SPI completion functions with explicit host service fixtures.

Source-level evidence only: no guest instructions, physical FIFO semantics,
DMA implementation, concurrency proof or platform integration is implied.
"""
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

from trace_hatch_idma_descriptors import ROOT, function

PINS = {
    'spi-pxa2xx-dma.c': 'ff166e80cf48f76e94219d3d8075cae5d084caa2085840e882f3b796aa16431d',
    'pxa2xx_ssp.h': '0fee1c5afa490b97b1135551aa929fe137e14755ae37786aed332480b3cee2f3',
}


def checked_source(name):
    raw = (ROOT / 'downloads' / ('helios-source-' + name)).read_bytes()
    if hashlib.sha256(raw).hexdigest() != PINS[name]:
        raise ValueError('Unexpected source: ' + name)
    return raw.decode('utf-8')


def run():
    source = checked_source('spi-pxa2xx-dma.c')
    header = checked_source('pxa2xx_ssp.h')
    names = ['pxa2xx_spi_dma_transfer_complete', 'pxa2xx_spi_dma_callback']
    bodies = '\n'.join(function(source, name) for name in names)
    symbols = ['SSSR_ROR', 'SSSR_TINT', 'SSSR_TFS', 'SSSR_RFS', 'SSSR_TUR', 'SSCR1_RSRE', 'SSCR1_TSRE',
               'SSCR1_TRAIL', 'SSTO']
    definitions = '\n'.join(next(line for line in header.splitlines()
                                if line.startswith('#define ' + name + '\t'))
                            for name in symbols)
    shim = r'''
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <errno.h>
typedef uint32_t u32;
#define BIT(n) (1u << (n))
struct spi_message { int status; };
struct spi_controller { struct spi_message *cur_msg; };
struct driver_data {
    struct spi_controller *controller;
    int dma_running;
    u32 mask_sr, dma_cr1, clear_sr;
    void *ssp;
};
static u32 status, control;
static bool atomic_dec_and_test(int *n) { return --*n == 0; }
static u32 read_SSSR_bits(struct driver_data *d,u32 mask) {
    (void)d; printf("READ %u\n", status & mask); return status & mask;
}
static void clear_SSCR1_bits(struct driver_data *d,u32 mask) {
    (void)d; control &= ~mask; printf("CONTROL %u\n",control);
}
static void write_SSSR_CS(struct driver_data *d,u32 mask) {
    (void)d; printf("CLEAR %u\n",mask);
}
static bool pxa25x_ssp_comp(struct driver_data *d) { (void)d; return false; }
static void pxa2xx_spi_write(struct driver_data *d,unsigned reg,u32 value) {
    (void)d; printf("WRITE %u %u\n",reg,value);
}
static void pxa_ssp_disable(void *ssp) { (void)ssp; puts("DISABLE"); }
static void spi_finalize_current_transfer(struct spi_controller *c) {
    printf("FINALIZE %d\n",c->cur_msg->status);
}
'''
    main = r'''
int main(void) {
    for(unsigned scenario=0;scenario<6;++scenario) {
        printf("BEGIN %u\n",scenario);
        struct spi_message msg={0}; struct spi_controller c={&msg};
        u32 services=SSCR1_RSRE|SSCR1_TSRE|SSCR1_TRAIL;
        struct driver_data d={&c,1,SSSR_ROR|SSSR_TINT|SSSR_TFS|SSSR_RFS|SSSR_TUR,services,
                             SSSR_ROR|SSSR_TINT,NULL};
        control=services|8; status=scenario==1 || scenario==4?SSSR_ROR:0;
        if(scenario==5) status=SSSR_TINT|SSSR_TFS|SSSR_RFS|SSSR_TUR;
        if(scenario==2 || scenario==3) pxa2xx_spi_dma_transfer_complete(&d,true);
        else pxa2xx_spi_dma_callback(&d);
        if(scenario==3) pxa2xx_spi_dma_callback(&d);
        if(scenario==4) pxa2xx_spi_dma_transfer_complete(&d,true);
        printf("END %d %d\n",d.dma_running,msg.status);
    }
    return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='cros-spi-completion-') as temp:
        src, exe = Path(temp)/'probe.c', Path(temp)/'probe.exe'
        src.write_text(shim+definitions+'\n'+bodies+main, encoding='utf-8')
        build = subprocess.run(['clang','-std=c17','-O2','-Wall','-Wextra',
                                '-Werror',str(src),'-o',str(exe)],
                               capture_output=True,text=True)
        if build.returncode:
            raise RuntimeError(build.stderr)
        output = subprocess.run([str(exe)],check=True,capture_output=True,
                                text=True,timeout=10).stdout
    cases = []
    for line in output.splitlines():
        if line.startswith('BEGIN '):
            cases.append(dict(scenario=int(line.split()[1]),events=[]))
        else:
            cases[-1]['events'].append(line)
    # Independent expectations, including exact ordering and duplicate suppression.
    for case in cases:
        n = case['scenario']
        error = n not in (0,5)
        read_status = 2621536 if n == 5 else 128 if error else 0
        expected = [] if n in (2,3) else ['READ ' + str(read_status)]
        expected += ['CONTROL 8','CLEAR 524416','WRITE 40 0']
        if error:
            expected += ['DISABLE']
        expected += ['FINALIZE ' + str(-5 if error else 0),
                     'END ' + str(-1 if n in (3,4) else 0) +
                     ' ' + str(-5 if error else 0)]
        if case['events'] != expected:
            raise AssertionError((case,expected))
    if len(cases) != 6:
        raise AssertionError('Missing scenarios')
    return dict(scope=__doc__.strip(),revision='a4b7ca125cbd',
                source_sha256=PINS,functions=names,cases=cases)


if __name__ == '__main__':
    print(json.dumps(run(),indent=2))
