#include "x86_firmware.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <emmintrin.h>
static uint8_t code[8];
static bool read_code(void *c,uint32_t a,void *out,size_t n){(void)c;if(a>sizeof code||n>sizeof code-a)return false;memcpy(out,code+a,n);return true;}
int main(void){
 struct x86_fw_bus bus={.read=read_code};unsigned cases=0;
 uint32_t inputs[]={0,1,0x80000000,0xdeadbeef,0xffffffff};
 for(unsigned mode=0;mode<2;mode++)for(unsigned direction=0;direction<2;direction++)
 for(unsigned x=0;x<8;x++)for(unsigned g=0;g<8;g++)for(unsigned k=0;k<5;k++){
  struct x86_fw_cpu cpu;x86_fw_reset(&cpu,0);cpu.ip=0;cpu.cr4=0x200;cpu.seg[X86_CS].db=mode;
  cpu.flags=0x8d7;cpu.fp_status=0x7801;cpu.fp_control=0;cpu.fp_tag=0x5555;
  for(unsigned j=0;j<8;j++){cpu.r[j]=0x12345678;for(unsigned z=0;z<4;z++)cpu.xmm[j][z]=0xa5a5a5a5;}
  code[0]=0x66;code[1]=0x0f;code[2]=direction?0x7e:0x6e;code[3]=(uint8_t)(0xc0|(x<<3)|g);
  cpu.r[g]=direction?~inputs[k]:inputs[k];cpu.xmm[x][0]=direction?inputs[k]:~inputs[k];
  struct x86_fw_cpu expected=cpu;expected.ip=4;
  if(!direction){
   __m128i native;__asm__ volatile("movd %1,%0":"=x"(native):"r"(inputs[k]));
   _mm_storeu_si128((__m128i *)(void *)expected.xmm[x],native);
  }else{
   __m128i native=_mm_loadu_si128((const __m128i *)(const void *)cpu.xmm[x]);uint32_t out;
   __asm__ volatile("movd %1,%0":"=r"(out):"x"(native));expected.r[g]=out;
  }
  assert(x86_fw_step(&cpu,&bus)==X86_FW_OK);assert(!memcmp(&cpu,&expected,sizeof cpu));cases++;
 }
 for(unsigned direction=0;direction<2;direction++)for(unsigned fault=0;fault<4;fault++){
  struct x86_fw_cpu cpu;x86_fw_reset(&cpu,0);cpu.ip=0;cpu.cr4=0x200;
  code[0]=0x66;code[1]=0x0f;code[2]=direction?0x7e:0x6e;code[3]=0xc0;
  if(fault==0)cpu.cr4=0;if(fault==1)cpu.cr0|=4;if(fault==2)cpu.cr0|=8;if(fault==3)code[3]=0;
  struct x86_fw_cpu before=cpu;
  assert(x86_fw_step(&cpu,&bus)==(fault==3?X86_FW_UNSUPPORTED:X86_FW_INVALID));
  assert(!memcmp(&cpu,&before,sizeof cpu));
 }
 printf("SSE2 MOVD: %u native-oracle register cases and 8 atomic rejection cases passed\n",cases);
}
