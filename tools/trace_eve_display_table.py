"""Execute pinned Eve i915 table helpers on original VBT; no GPU emulation."""
import json
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from audit_eve_vbt import ROOT, AP, PINS, checked, extract
from inventory_firmware_stages import find_fmap


def run():
    source = checked(ROOT / 'downloads/eve-intel_bios.c', PINS['eve-intel_bios.c']).decode()
    defs = checked(ROOT / 'downloads/eve-intel_vbt_defs.h', PINS['eve-intel_vbt_defs.h']).decode()
    opregion_hash = '736ef533e04f4db3865e5e397223e98d74a9301be7d7133b29b93f4e77d17ec2'
    checked(ROOT / 'downloads/eve-intel_opregion.c', opregion_hash)
    ap = checked(ROOT / 'images/eve-stock-ap.bin', AP)
    _, raw = extract(ap, find_fmap(ap)['areas']['COREBOOT'])

    def structure(name):
        return re.search(r'^struct ' + name + r' \{.*?^\} __packed;', defs, re.S | re.M)[0]

    def function(name):
        return re.search(r'^static [^;{}]*?\b' + name + r'\(.*?^\}', source, re.S | re.M)[0]

    c = defs[:defs.index('/*\n * This information')]
    c += '''
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
#define __packed __attribute__((packed))
'''
    c += re.search(r'enum bdb_block_id \{.*?\};', defs, re.S)[0]
    for name in ('bdb_header', 'child_device_config', 'bdb_general_definitions',
                 'bdb_lvds_options', 'lvds_lfp_data_ptr', 'bdb_lvds_lfp_data_ptrs',
                 'lvds_fp_timing', 'lvds_dvo_timing', 'lvds_pnp_id',
                 'lvds_lfp_data_entry', 'bdb_lvds_lfp_data'):
        c += '\n' + structure(name)
    c += '''
struct drm_display_mode {
 int hdisplay,hsync_start,hsync_end,htotal,vdisplay,vsync_start,vsync_end,vtotal;
 int clock,type,flags,width_mm,height_mm;
};
#define DRM_MODE_TYPE_PREFERRED 1
#define DRM_MODE_FLAG_PHSYNC 1
#define DRM_MODE_FLAG_NHSYNC 2
#define DRM_MODE_FLAG_PVSYNC 4
#define DRM_MODE_FLAG_NVSYNC 8
#define drm_mode_set_name(m) ((void)(m))
'''
    # Original find_section uses an int index and unsigned total. Keep its code
    # unchanged; suppress that existing diagnostic only around imported helpers.
    c += '\n#pragma clang diagnostic push\n#pragma clang diagnostic ignored "-Wsign-compare"\n'
    for name in ('_get_blocksize', 'find_section', 'get_lvds_dvo_timing', 'fill_detail_timing_data'):
        c += '\n' + function(name)
    c += '\n#pragma clang diagnostic pop\n'
    c += '\nstatic unsigned char raw[]={' + ','.join(map(str, raw)) + '};\n'
    c += r'''
int main(void) {
 const struct bdb_header *b=(const void *)(raw+48);
 const struct bdb_general_definitions *g=find_section(b,BDB_GENERAL_DEFINITIONS);
 const struct bdb_lvds_options *o=find_section(b,BDB_LVDS_OPTIONS);
 const struct bdb_lvds_lfp_data_ptrs *p=find_section(b,BDB_LVDS_LFP_DATA_PTRS);
 const struct bdb_lvds_lfp_data *d=find_section(b,BDB_LVDS_LFP_DATA);
 if(!g||!o||!p||!d||g->child_dev_size!=38||o->panel_type>15)return 1;
 unsigned sz=_get_blocksize((const u8 *)g-3);
 if(sz<sizeof(*g)||(sz-sizeof(*g))%g->child_dev_size)return 2;
 printf("panel %u %u %u\n",o->panel_type,o->pixel_dither,g->child_dev_size);
 for(unsigned i=0;i<(sz-sizeof(*g))/g->child_dev_size;i++) {
  struct child_device_config child={0};
  memcpy(&child,(const u8 *)g+sizeof(*g)+i*g->child_dev_size,g->child_dev_size);
  if(!child.device_type)continue;
  printf("child %u %u %u %u %u %u %u %u\n",i,child.device_type,child.dvo_port,
    child.aux_channel,child.ddc_pin,child.dp_support,child.hdmi_support,child.dp_usb_type_c);
 }
 const struct lvds_dvo_timing *t=get_lvds_dvo_timing(d,p,o->panel_type);
 const u8 *lo=(const u8 *)d,*hi=lo+_get_blocksize(lo-3);
 if((const u8 *)t<lo||(const u8 *)t>hi||sizeof(*t)>(size_t)(hi-(const u8 *)t))return 3;
 struct drm_display_mode m={0};fill_detail_timing_data(&m,t);
 printf("mode %d %d %d %d %d %d %d %d %d %d %d\n",m.hdisplay,m.hsync_start,
   m.hsync_end,m.htotal,m.vdisplay,m.vsync_start,m.vsync_end,m.vtotal,m.clock,m.width_mm,m.height_mm);
 if(find_section(b,(enum bdb_block_id)51)!=NULL)return 4;
 if(find_section(b,(enum bdb_block_id)255)!=NULL)return 5;
 ((struct bdb_header *)(raw+48))->bdb_size=22;
 if(find_section(b,BDB_GENERAL_DEFINITIONS)!=NULL)return 6;
 return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix='eve-display-') as tmp:
        src, exe = Path(tmp) / 'probe.c', Path(tmp) / 'probe.exe'
        src.write_text(c)
        subprocess.run(['clang', '-std=c17', '-Wall', '-Wextra', '-Werror', str(src), '-o', str(exe)], check=True)
        output = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout
    result = {'source_revision': 'ca5ac6161115', 'opregion_source_sha256': opregion_hash,
              'scope': __doc__, 'children': []}
    for line in output.splitlines():
        kind, *values = line.split()
        values = list(map(int, values))
        keys = {'panel': ['vbt_index', 'pixel_dither', 'child_record_bytes'],
                'child': ['index', 'device_type', 'dvo_port', 'aux_channel', 'ddc_pin',
                          'dp_support', 'hdmi_support', 'dp_usb_type_c'],
                'mode': ['hdisplay', 'hsync_start', 'hsync_end', 'htotal', 'vdisplay',
                         'vsync_start', 'vsync_end', 'vtotal', 'clock_khz', 'width_mm', 'height_mm']}[kind]
        record = dict(zip(keys, values, strict=True))
        if kind == 'child':
            result['children'].append(record)
        else:
            result[kind] = record
    bdb = struct.unpack_from('<I', raw, 28)[0]
    end = bdb + struct.unpack_from('<H', raw, bdb + 20)[0]
    ident, size = struct.unpack_from('<BH', raw, 4429)
    result['truncated_tail'] = {'vbt_offset': 4429, 'block_id': ident,
                                'payload_bytes': size, 'declared_bdb_end': end,
                                'required_end': 4429 + 3 + size,
                                'original_find_section_returns_null': True}
    result['negative_cases_passed'] = 3
    return result


if __name__ == '__main__':
    print(json.dumps(run(), indent=2))
