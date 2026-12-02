"""Compile pinned original descriptor constructors in an analysis-only harness.

Not original guest execution, hardware observation or a DMA implementation.
Original function bodies, descriptor structures and CTL definitions are used
unchanged. Linux service/containing types are replaced by explicit host fixtures.
Requires clang and the source snapshots named below; performs no downloads.
"""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PINS = {
    'idma64.c': 'e7fe2f4548271833fe575f47074e5253661e0800a18e654d89015bfba1972df8',
    'idma64.h': 'ad816c6a12774a43e75e9d9fe0583ae7168a1de5a1e2c5147fc5264900a50389',
}


def checked_source(name):
    raw = (ROOT / 'downloads' / ('helios-source-' + name)).read_bytes()
    if hashlib.sha256(raw).hexdigest() != PINS[name]:
        raise ValueError('Unexpected source: ' + name)
    return raw.decode('utf-8')


def function(source, name):
    start = source.index('static void ' + name + '(')
    # These pinned functions contain no nested column-zero closing braces.
    return source[start:source.index('\n}', start) + 2]


def run():
    source, header = checked_source('idma64.c'), checked_source('idma64.h')
    funcs = [function(source, n) for n in
             ['convert_burst', 'idma64_hw_desc_fill', 'idma64_desc_fill']]
    defines = '\n'.join(line for line in header.splitlines()
                        if re.match(r'#define IDMA64C_CTL[HL]_', line))
    structs = header[header.index('struct idma64_lli {'):
                     header.index('struct idma64_desc {')]
    shim = r'''
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <assert.h>
typedef uint32_t u32;
typedef uint64_t u64;
typedef uint64_t dma_addr_t;
enum dma_transfer_direction { DMA_MEM_TO_DEV = 1, DMA_DEV_TO_MEM = 2 };
#define __ffs(x) ((unsigned)__builtin_ctzll((uint64_t)(x)))
#define __fls(x) ((unsigned)(31 - __builtin_clz((uint32_t)(x))))
struct dma_slave_config {
    uint64_t src_addr, dst_addr;
    uint32_t src_addr_width, dst_addr_width, src_maxburst, dst_maxburst;
};
struct idma64_chan { struct dma_slave_config config; };
struct idma64_hw_desc;
struct idma64_desc {
    enum dma_transfer_direction direction;
    struct idma64_hw_desc *hw;
    unsigned ndesc;
    size_t length;
};
'''
    main = r'''
int main(void) {
    _Static_assert(sizeof(struct idma64_lli) == 40, "LLI size");
    _Static_assert(offsetof(struct idma64_lli, ctllo) == 24, "CTL low");
    _Static_assert(offsetof(struct idma64_lli, ctlhi) == 28, "CTL high");
    _Static_assert(offsetof(struct idma64_lli, sstat) == 32, "source status");
    _Static_assert(offsetof(struct idma64_lli, dstat) == 36, "dest status");
    const unsigned lengths[] = {64, 66, 63};
    for (unsigned dir = 1; dir <= 2; ++dir) {
        for (unsigned c = 0; c < 3; ++c) {
            struct idma64_lli lli[2] = {0};
            struct idma64_hw_desc hw[] = {
                {&lli[0], 0x100002000ULL, 0x100000000ULL, lengths[c]},
                {&lli[1], 0x100002028ULL, 0x100001000ULL, 4}
            };
            struct idma64_chan channel = {
                {0xfe010010, 0xfe010010, 1, 1, 2, 4}
            };
            convert_burst(&channel.config.src_maxburst);
            convert_burst(&channel.config.dst_maxburst);
            assert(channel.config.src_maxburst == 1);
            assert(channel.config.dst_maxburst == 2);
            struct idma64_desc d = {(enum dma_transfer_direction)dir, hw, 2, 0};
            idma64_desc_fill(&channel, &d);
            for (unsigned n = 0; n < 2; ++n) {
                printf("%u %u %u %zu %llu %llu %llu %u %u %u %u\n",
                       dir, c, n, d.length,
                       (unsigned long long)lli[n].sar,
                       (unsigned long long)lli[n].dar,
                       (unsigned long long)lli[n].llp,
                       lli[n].ctllo, lli[n].ctlhi, lli[n].sstat, lli[n].dstat);
            }
        }
    }
    return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='cros-idma-source-') as temp:
        src, exe = Path(temp) / 'probe.c', Path(temp) / 'probe.exe'
        src.write_text(shim + defines + '\n' + structs + '\n' +
                       '\n'.join(funcs) + main, encoding='utf-8')
        subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                        str(src), '-o', str(exe)], check=True, capture_output=True)
        output = subprocess.run([str(exe)], check=True, capture_output=True,
                                text=True, timeout=10).stdout
    rows = []
    for line in output.splitlines():
        direction, case, n, total, sar, dar, llp, low, high, ss, ds = map(int, line.split())
        size = [64, 66, 63][case] if n == 0 else 4
        memory_width = [2, 1, 0][case] if n == 0 else 2
        memory = 0x100000000 if n == 0 else 0x100001000
        expected_low = (1 << 14) | (2 << 11)
        if direction == 1:
            expected_low |= (1 << 20) | (1 << 8) | (memory_width << 4)
            assert (sar, dar) == (memory, 0xfe010010)
        else:
            expected_low |= (2 << 20) | (1 << 10) | (memory_width << 1)
            assert (sar, dar) == (0xfe010010, memory)
        expected_low |= ((1 << 28) | (1 << 27)) if n == 0 else 1
        assert low == expected_low
        assert high == size  # bytes, not elements or length-minus-one
        assert llp == (0x100002028 if n == 0 else 0)
        assert total == [64, 66, 63][case] + 4
        assert ss == ds == 0
        rows.append(dict(direction=direction, case=case, descriptor=n,
                         total_bytes=total, sar=hex(sar), dar=hex(dar), llp=hex(llp),
                         ctllo=hex(low), ctlhi=hex(high)))
    assert len(rows) == 12
    return {
        'scope': 'Host-compiled original source functions with synthetic fixtures; not original guest or physical DMA execution',
        'kernel_revision': 'a4b7ca125cbd', 'source_sha256': PINS,
        'original_functions': ['convert_burst', 'idma64_hw_desc_fill', 'idma64_desc_fill'],
        'fixtures': 'Two descriptors; 64-bit RAM/LLI addresses; 8-bit peripheral; input bursts 2/4; both directions; first lengths 64/66/63, second length 4',
        'compiler': subprocess.run(['clang', '--version'], check=True, capture_output=True,
                                   text=True).stdout.splitlines()[0],
        'results': rows,
    }


if __name__ == '__main__':
    print(json.dumps(run(), indent=2))
