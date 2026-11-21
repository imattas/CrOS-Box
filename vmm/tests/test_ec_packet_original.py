"""Compare framing to unmodified functions from Eve's original EC revisions.

Compiles the original two packet functions with host-only type/dispatch shims.
This is not execution of the EC firmware image or guest integration.
"""
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


def function(source, name):
    start = source.index('void ' + name + '(')
    body = source.index('{', start)
    level = 1
    end = body + 1
    while level:
        level += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


SHIM = r'''
#include "ec_host_packet.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define ASSERT assert
#define EC_HOST_REQUEST_VERSION 3
#define EC_HOST_RESPONSE_VERSION 3
#define EC_RES_SUCCESS 0
#define EC_RES_INVALID_CHECKSUM 7
#define EC_RES_INVALID_HEADER 12
#define EC_RES_REQUEST_TRUNCATED 13
#define EC_RES_RESPONSE_TOO_BIG 14
struct ec_host_request {uint8_t struct_version,checksum;uint16_t command;uint8_t command_version,reserved;uint16_t data_len;};
struct ec_host_response {uint8_t struct_version,checksum;uint16_t result,data_len,reserved;};
_Static_assert(sizeof(struct ec_host_request)==8,"request ABI");
_Static_assert(sizeof(struct ec_host_response)==8,"response ABI");
struct host_packet {const void *request;void *request_temp;size_t request_size,request_max;void *response;size_t response_max,response_size;int driver_result;void (*send_response)(struct host_packet *);};
struct host_cmd_handler_args {int result,command,version;const void *params;size_t params_size;void *response;size_t response_max,response_size;void (*send_response)(struct host_cmd_handler_args *);};
static struct host_packet *pkt0;
static struct host_cmd_handler_args args0;
static unsigned mode,old_calls,new_calls,completions;
static void host_command_received(struct host_cmd_handler_args *);
'''

HARNESS = r'''
static void value(unsigned cmd,unsigned version,const uint8_t *data,size_t n,struct ec_packet_reply *r){
 r->result=mode==4?3:0;r->size=mode==0?0:mode==1?4:mode==2?248:249;
 if(mode==5){r->size=28;r->data[0]=0x12;r->data[1]=0x34;r->data[24]=0x56;r->data[27]=0x78;return;}
 uint8_t seed=(uint8_t)(cmd+(cmd>>8)+version);for(size_t i=0;i<n;i++)seed^=data[i];
 for(size_t i=0;i<r->size&&i<248;i++)r->data[i]=(uint8_t)(seed+i);
}
static bool dispatch(void *unused,uint16_t cmd,uint8_t ver,const uint8_t *data,size_t n,struct ec_packet_reply *r){
 (void)unused;new_calls++;value(cmd,ver,data,n,r);return true;
}
static void host_command_received(struct host_cmd_handler_args *a){
 old_calls++;struct ec_packet_reply r={0};memcpy(r.data,a->response,a->response_max);value(a->command,a->version,a->params,a->params_size,&r);
 a->result=r.result;a->response_size=r.size;size_t copy=r.size<248?r.size:248;
 if(copy>a->response_max)copy=a->response_max;
 memcpy(a->response,r.data,copy);host_packet_respond(a);
}
static void finished(struct host_packet *p){(void)p;completions++;}
int main(void){
 unsigned cases=0;
 for(unsigned preserve=0;preserve<2;preserve++)for(size_t received=0;received<=257;received++)for(unsigned variation=0;variation<8;variation++)for(mode=0;mode<5+preserve;mode++){
  uint8_t request[256],temp[256],original[256],model[256];
  for(unsigned i=0;i<256;i++)request[i]=(uint8_t)(i*13+variation);
  size_t len=variation==0?0:variation==1?4:variation==2?248:variation==3?249:variation==4?65535:4;
  request[0]=variation==5?2:3;request[1]=0;request[2]=0x34;request[3]=0x12;request[4]=7;request[5]=variation==6?1:0;request[6]=(uint8_t)len;request[7]=(uint8_t)(len>>8);
  if(len<=248){uint8_t sum=0;for(size_t i=0;i<8+len;i++)sum+=request[i];request[1]=(uint8_t)-sum;}
  if(variation==7)request[1]++;
  size_t cap=(received&1)?256:8;memset(original,0xcc,256);memset(model,0xcc,256);memset(&args0,0,sizeof args0);
  struct host_packet p={request,temp,received,256,original,cap,0,0,finished};
  old_calls=new_calls=completions=0;host_packet_receive(&p);size_t written=999;
  assert((preserve?ec_host_packet_preserve:ec_host_packet)(request,received,model,cap,&written,dispatch,NULL));
  assert(written==p.response_size&&old_calls==new_calls&&completions==1);
  assert(!memcmp(original,model,written));cases++;
 }
 printf("%u original-source differential packet cases passed\n",cases);return 0;
}
'''


class OriginalPackets(unittest.TestCase):
    def test_original_revisions(self):
        records = json.loads((ROOT / 'docs/eve-ec-contract-evidence.json').read_text())['firmware_sources']
        for revision in ('859d2ea99', 'ba2088ed3'):
            with self.subTest(revision=revision), tempfile.TemporaryDirectory() as directory:
                path = ROOT / ('downloads/eve-ec-' + revision + '-common_host_command.c')
                raw = path.read_bytes()
                expected = next(x['sha256'] for x in records if revision in x['url'] and x['url'].endswith('/common/host_command.c'))
                self.assertEqual(hashlib.sha256(raw).hexdigest(), expected)
                source = raw.decode()
                generated = SHIM + function(source, 'host_packet_respond') + '\n' + function(source, 'host_packet_receive') + HARNESS
                c = Path(directory) / 'original.c'
                exe = Path(directory) / 'original.exe'
                c.write_text(generated)
                subprocess.run(['clang', '-std=c17', '-O2', '-I' + str(ROOT / 'vmm/include'), str(c),
                                str(ROOT / 'vmm/src/ec_host_packet.c'), '-o', str(exe)], check=True, timeout=30)
                subprocess.run([str(exe)], check=True, timeout=20)


if __name__ == '__main__':
    unittest.main()
