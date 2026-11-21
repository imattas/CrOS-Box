#include "w25x40.h"
#include <stdlib.h>
#include <string.h>
static bool valid(const struct w25x40 *f){return f&&f->bytes&&!f->fault&&!(f->status_nv&~0xbcu);}
static bool idle(const struct w25x40 *f){return valid(f)&&!f->busy;}
static bool range(size_t off,size_t n){return off<=W25X40_SIZE&&n<=W25X40_SIZE-off;}
bool w25x40_init(struct w25x40 *f,uint8_t *bytes,uint8_t status,bool wp,w25x40_commit commit,w25x40_status_commit commit_status,void *context){
 if(!f||!bytes||(status&~0xbcu))return false;
 *f=(struct w25x40){.bytes=bytes,.status_nv=status,.wp_asserted=wp,.commit=commit,.commit_status=commit_status,.context=context};return true;
}
bool w25x40_status(const struct w25x40 *f,uint8_t *out){
 if(!valid(f)||!out)return false;
 *out=f->status_nv|(f->wel?2:0)|(f->busy?1:0);return true;
}
bool w25x40_write_enable(struct w25x40 *f,bool enabled){if(!idle(f))return false;f->wel=enabled;return true;}
bool w25x40_set_wp(struct w25x40 *f,bool asserted){if(!idle(f))return false;f->wp_asserted=asserted;return true;}
bool w25x40_unprotected(const struct w25x40 *f,size_t off,size_t n){
 if(!valid(f)||!range(off,n))return false;
 unsigned bp=(f->status_nv>>2)&7;
 size_t length=bp>=4?W25X40_SIZE:bp?((size_t)0x10000<<(bp-1)):0;
 size_t start=(f->status_nv&0x20)?0:W25X40_SIZE-length;
 return !n||!length||off>=start+length||off+n<=start;
}
bool w25x40_read(const struct w25x40 *f,size_t off,uint8_t *out,size_t n){
 if(!idle(f)||(!out&&n)||!range(off,n))return false;
 if(n)memmove(out,f->bytes+off,n);return true;
}
bool w25x40_begin_status(struct w25x40 *f,uint8_t status){
 if(!idle(f)||!f->wel||!f->commit_status||((f->status_nv&0x80)&&f->wp_asserted))return false;
 f->pending_status=status&0xbc;f->pending=1;f->busy=true;return true;
}
bool w25x40_begin_program(struct w25x40 *f,size_t off,const uint8_t *data,size_t n){
 if(!idle(f)||!f->wel||!f->commit||!data||!n||n>256||off>=W25X40_SIZE)return false;
 size_t page=off&~(size_t)255;
 if(!w25x40_unprotected(f,page,256))return false;
 /* The cited page-program contract specifies previously erased locations.
  * Reprogramming non-erased bytes is outside this model's verified scope. */
 for(size_t i=0;i<n;i++)if(f->bytes[page+((off+i)&255)]!=0xff)return false;
 memcpy(f->page,f->bytes+page,256);
 for(size_t i=0;i<n;i++)f->page[(off+i)&255]=data[i];
 f->offset=page;f->count=256;f->pending=2;f->busy=true;return true;
}
bool w25x40_begin_erase(struct w25x40 *f,size_t off,size_t n){
 if(!idle(f)||!f->wel||!f->commit||off>=W25X40_SIZE||
    (n!=4096&&n!=32768&&n!=65536&&n!=W25X40_SIZE)||(n==W25X40_SIZE&&off))return false;
 size_t start=off&~(n-1);
 if(!w25x40_unprotected(f,start,n))return false;
 f->offset=start;f->count=n;f->pending=3;f->busy=true;return true;
}
bool w25x40_complete(struct w25x40 *f){
 if(!valid(f)||!f->busy)return false;
 bool ok;
 if(f->pending==1){
  ok=f->commit_status(f->context,f->pending_status);
  if(ok)f->status_nv=f->pending_status;
 }else if(f->pending==2){
  ok=f->commit(f->context,f->offset,f->page,f->count);
  if(ok)memcpy(f->bytes+f->offset,f->page,f->count);
 }else if(f->pending==3){
  uint8_t *erased=malloc(f->count);if(!erased)return false;
  memset(erased,0xff,f->count);ok=f->commit(f->context,f->offset,erased,f->count);free(erased);
  if(ok)memset(f->bytes+f->offset,0xff,f->count);
 }else return false;
 if(!ok){f->fault=true;return false;}
 f->pending=0;f->busy=false;f->wel=false;return true;
}
bool w25x40_power_cycle(struct w25x40 *f){if(!idle(f))return false;f->wel=false;return true;}
