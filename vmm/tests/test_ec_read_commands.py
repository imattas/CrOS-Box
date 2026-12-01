"""Native EC read-command tests backed by the pinned original EC image."""
from pathlib import Path
import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'vmm/tools'))
from inspect_eve_ec import inspect, MEMBER


def original_function(source, name):
    start = source.index('static int ' + name + '(')
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


SHIM = r'''
#include "ec_read_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define EC_SUCCESS 0
#define EC_RES_SUCCESS 0
#define EC_RES_ERROR 2
#define EC_RES_OVERFLOW 11
#define EC_LPC_HOST_PACKET_SIZE 256
#define EC_FLASH_REGION_START 0
struct host_cmd_handler_args {const void *params;void *response;size_t response_size,response_max;};
struct ec_params_hello {uint32_t in_data;};
struct ec_response_hello {uint32_t out_data;};
struct ec_params_flash_read {uint32_t offset,size;};
struct ec_response_get_protocol_info {uint32_t protocol_versions;uint16_t max_request_packet_size,max_response_packet_size;uint32_t flags;};
_Static_assert(sizeof(struct ec_response_get_protocol_info)==12,"protocol ABI");
static uint8_t backing[EVE_EC_FLASH_SIZE];
static int failing;
static int flash_read(int off,int size,void *out){
 if(failing||off<0||size<0||(unsigned)off>EVE_EC_FLASH_SIZE||(unsigned)size>EVE_EC_FLASH_SIZE-(unsigned)off)return -1;
 memcpy(out,backing+off,(size_t)size);return 0;
}
static bool model_read(void *ctx,uint32_t off,uint8_t *out,size_t n){(void)ctx;return flash_read((int)off,(int)n,out)==0;}
'''

COMPARE = r'''
int main(int argc,char **argv){
 assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);assert(fread(backing,1,sizeof backing,f)==sizeof backing);assert(fgetc(f)==EOF);fclose(f);
 struct ec_read_backend backend={model_read,NULL,NULL};unsigned cases=0;
 const uint32_t lengths[]={0,1,32,248,249,0xffffffffu};
 for(unsigned i=0;i<2048;i++)for(unsigned which=0;which<3;which++){
  uint32_t offsets[]={0,388,262468,0x7ffff,0x80000,0x80001,0xffffffffu,i*251u};
  uint32_t params[2]={offsets[i%8],lengths[(i/8)%6]};if(which==0)params[0]=0xffffffffu-i*1234567u;
  failing=(i/48)%2;uint8_t expected[248]={0};struct ec_packet_reply actual;
  struct host_cmd_handler_args args={params,expected,0,248};int result;
  unsigned command=which==0?1:which==1?11:17;
  if(which==0)result=host_command_hello(&args);
  else if(which==1)result=lpc_get_protocol_info(&args);
  else result=flash_command_read(&args);
  assert(ec_read_commands(&backend,(uint16_t)command,0,(const uint8_t *)params,8,&actual));
  assert(actual.result==result&&actual.size==args.response_size);
  assert(!memcmp(actual.data,expected,actual.size));cases++;
 }
 printf("%u original EC command-handler comparisons passed\n",cases);return 0;
}
'''


class ReadCommands(unittest.TestCase):
    def test_original_handlers(self):
        package = ROOT / 'downloads/eve-firmwareupdate'
        inspect(package)
        evidence = json.loads((ROOT / 'docs/eve-ec-contract-evidence.json').read_text())['firmware_sources']
        for revision in ('859d2ea99', 'ba2088ed3'):
            with self.subTest(revision=revision), tempfile.TemporaryDirectory() as directory:
                code = SHIM
                for filename, function in [('common_host_command.c', 'host_command_hello'),
                                           ('chip_npcx_lpc.c', 'lpc_get_protocol_info'),
                                           ('common_flash.c', 'flash_command_read')]:
                    path = ROOT / ('downloads/eve-ec-' + revision + '-' + filename)
                    raw = path.read_bytes()
                    suffix = filename.replace('_', '/', 1)
                    if filename == 'chip_npcx_lpc.c':
                        suffix = 'chip/npcx/lpc.c'
                    expected = next(x['sha256'] for x in evidence if revision in x['url'] and x['url'].endswith('/' + suffix))
                    self.assertEqual(hashlib.sha256(raw).hexdigest(), expected)
                    code += original_function(raw.decode(), function) + '\n'
                code += COMPARE
                source = Path(directory) / 'original.c'
                source.write_text(code)
                image = Path(directory) / 'ec.bin'
                with zipfile.ZipFile(package) as archive:
                    image.write_bytes(archive.read(MEMBER))
                exe = Path(directory) / 'original.exe'
                subprocess.run(['clang', '-std=c17', '-O2', '-I' + str(ROOT / 'vmm/include'), str(source),
                                str(ROOT / 'vmm/src/ec_read_commands.c'), str(ROOT / 'vmm/src/ec_flash_protect.c'), '-o', str(exe)], check=True, timeout=30)
                subprocess.run([str(exe), str(image)], check=True, timeout=20)

    def test_original_backing(self):
        package = ROOT / 'downloads/eve-firmwareupdate'
        inspect(package)  # Requires exact original package and member hashes.
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / 'ec.bin'
            with zipfile.ZipFile(package) as archive:
                image.write_bytes(archive.read(MEMBER))
            exe = Path(directory) / 'test.exe'
            subprocess.run(['clang', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror',
                            '-I' + str(ROOT / 'vmm/include'),
                            str(ROOT / 'vmm/tests/test_ec_read_commands.c'),
                            str(ROOT / 'vmm/src/ec_read_commands.c'), str(ROOT / 'vmm/src/ec_flash_protect.c'),
                            str(ROOT / 'vmm/src/ec_host_packet.c'), '-o', str(exe)], check=True, timeout=30)
            subprocess.run([str(exe), str(image)], check=True, timeout=20)


if __name__ == '__main__':
    unittest.main()
