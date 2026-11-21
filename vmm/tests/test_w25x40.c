#include "w25x40.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t bytes[W25X40_SIZE],saved[W25X40_SIZE];
static struct w25x40 flash;
static FILE *store;
static unsigned fail;
static unsigned commits;
static bool commit(void *ctx,size_t offset,const uint8_t *data,size_t n){
 assert(ctx==store&&flash.busy&&flash.wel);commits++;
 if(fail){if(fail==2){assert(!fseek(store,(long)offset+1,SEEK_SET));assert(fwrite(data,1,1,store)==1);assert(!fflush(store));}return false;}
 assert(!fseek(store,(long)offset+1,SEEK_SET));assert(fwrite(data,1,n,store)==n);assert(!fflush(store));return true;
}
static bool commit_status(void *ctx,uint8_t status){
 assert(ctx==store&&flash.busy&&flash.wel);commits++;
 if(fail)return false;
 assert(!fseek(store,0,SEEK_SET));assert(fputc(status,store)!=EOF);assert(!fflush(store));return true;
}
static void load(uint8_t status,bool wp){assert(w25x40_init(&flash,bytes,status,wp,commit,commit_status,store));}
static void status_write(uint8_t status){assert(w25x40_write_enable(&flash,true));assert(w25x40_begin_status(&flash,status));assert(w25x40_complete(&flash));}
int main(void){
 store=tmpfile();assert(store);memset(bytes,0xff,sizeof bytes);assert(fputc(0,store)!=EOF);assert(fwrite(bytes,1,sizeof bytes,store)==sizeof bytes);assert(!fflush(store));
 /* Literal datasheet range table: BP=4..7 protects the whole array. */
 const size_t lengths[]={0,0x10000,0x20000,0x40000,0x80000,0x80000,0x80000,0x80000};
 for(unsigned tb=0;tb<2;tb++)for(unsigned bp=0;bp<8;bp++)for(unsigned srp=0;srp<2;srp++){
  load((uint8_t)((tb<<5)|(bp<<2)|(srp<<7)),false);
  size_t n=lengths[bp],start=tb?0:W25X40_SIZE-n;
  for(size_t a=0;a<W25X40_SIZE;a+=4096)assert(w25x40_unprotected(&flash,a,4096)==!(n&&a<start+n&&a+4096>start));
  assert(w25x40_unprotected(&flash,W25X40_SIZE,0));assert(!w25x40_unprotected(&flash,W25X40_SIZE,1));
 }
 load(0,false);uint8_t in[]={0x0f,0xf0,0xaa,0x55},status;
 assert(!w25x40_begin_program(&flash,254,in,4));assert(w25x40_write_enable(&flash,true));
 assert(w25x40_begin_program(&flash,254,in,4));assert(bytes[254]==0xff&&bytes[0]==0xff);
 assert(w25x40_status(&flash,&status)&&status==3);
 assert(!w25x40_power_cycle(&flash)&&!w25x40_write_enable(&flash,false)&&!w25x40_set_wp(&flash,true));
 assert(!w25x40_begin_erase(&flash,0,4096)&&!w25x40_read(&flash,0,in,1));
 assert(w25x40_complete(&flash));assert(bytes[254]==0x0f&&bytes[255]==0xf0&&bytes[0]==0xaa&&bytes[1]==0x55);
 assert(w25x40_status(&flash,&status)&&status==0);
 uint8_t ones=0xff;assert(w25x40_write_enable(&flash,true));struct w25x40 nonerased=flash;
 assert(!w25x40_begin_program(&flash,0,&ones,1)&&!memcmp(&nonerased,&flash,sizeof flash)&&bytes[0]==0xaa);
 status_write(0xac);assert(w25x40_set_wp(&flash,true));
 assert(w25x40_write_enable(&flash,true));unsigned before=commits;
 assert(!w25x40_begin_status(&flash,0));assert(!w25x40_begin_program(&flash,0,in,4));assert(!w25x40_begin_erase(&flash,0x3ffff,4096));
 assert(commits==before&&w25x40_status(&flash,&status)&&status==0xae);
 assert(w25x40_read(&flash,0,in,4)); /* Protection does not prevent reads. */
 assert(w25x40_begin_program(&flash,0x40000,in,4)&&w25x40_complete(&flash));
 assert(w25x40_power_cycle(&flash)&&flash.status_nv==0xac&&!flash.wel);
 /* Reload persisted status/array into a new power-on context. */
 assert(!fseek(store,0,SEEK_SET));int stored_status=fgetc(store);assert(stored_status==0xac);
 assert(fread(bytes,1,sizeof bytes,store)==sizeof bytes);load((uint8_t)stored_status,true);
 assert(!w25x40_unprotected(&flash,0,1)&&w25x40_unprotected(&flash,0x40000,1));
 assert(w25x40_set_wp(&flash,false));status_write(0x43);assert(flash.status_nv==0); /* Reserved/BUSY/WEL inputs ignored. */
 assert(w25x40_write_enable(&flash,true)&&w25x40_begin_erase(&flash,100,4096));
 assert(w25x40_complete(&flash));for(unsigned i=0;i<4096;i++)assert(bytes[i]==0xff);
 const size_t erases[]={32768,65536,W25X40_SIZE};
 for(unsigned i=0;i<3;i++){
  memset(bytes,0,sizeof bytes);assert(w25x40_write_enable(&flash,true)&&w25x40_begin_erase(&flash,0,erases[i]));
  assert(bytes[0]==0&&w25x40_complete(&flash));
  for(size_t j=0;j<sizeof bytes;j++)assert(bytes[j]==(j<erases[i]?0xff:0));
 }
 assert(!w25x40_read(&flash,W25X40_SIZE,in,1)&&!w25x40_read(&flash,0,NULL,1));
 assert(w25x40_read(&flash,W25X40_SIZE,NULL,0));
 assert(w25x40_write_enable(&flash,true));struct w25x40 old=flash;
 assert(!w25x40_begin_program(&flash,W25X40_SIZE,in,1));assert(!w25x40_begin_program(&flash,0,in,0));assert(!w25x40_begin_program(&flash,0,in,257));
 assert(!w25x40_begin_erase(&flash,0,1234)&&!w25x40_begin_erase(&flash,SIZE_MAX,4096));assert(!memcmp(&old,&flash,sizeof old));
 /* Persistence failure cannot acknowledge completion or publish staged bytes. */
 memcpy(saved,bytes,sizeof bytes);fail=2;
 assert(w25x40_begin_program(&flash,0,in,4)&&!w25x40_complete(&flash));
 assert(flash.fault&&!memcmp(saved,bytes,sizeof bytes));assert(!w25x40_power_cycle(&flash)&&!w25x40_status(&flash,&status));
 assert(!fseek(store,1,SEEK_SET)&&fgetc(store)==in[0]); /* Partial persistence really occurred. */
 fail=false;load(0,false);assert(w25x40_write_enable(&flash,true));fail=true;
 assert(w25x40_begin_status(&flash,0xac)&&!w25x40_complete(&flash)&&flash.status_nv==0&&flash.fault);
 fail=false;load(0,false);assert(w25x40_write_enable(&flash,true));assert(w25x40_power_cycle(&flash)&&!flash.wel);
 old=flash;assert(!w25x40_init(&flash,bytes,0x40,false,commit,commit_status,store)&&!memcmp(&old,&flash,sizeof old));
 assert(w25x40_init(&flash,bytes,0,false,NULL,NULL,NULL)&&w25x40_write_enable(&flash,true));old=flash;
 assert(!w25x40_begin_program(&flash,0,in,1)&&!w25x40_begin_erase(&flash,0,4096)&&!w25x40_begin_status(&flash,0xac));
 assert(!memcmp(&old,&flash,sizeof old));
 assert(!w25x40_complete(&flash));assert(!fclose(store));
 puts("W25X40 protection table, staged memory effects, WP/SRP, reload and failed-commit tests passed");return 0;
}
