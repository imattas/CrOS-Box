#include "ec_pd_hash.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
 struct ec_pd_hash h;ec_pd_hash_init(&h);struct ec_packet_reply r;uint8_t p[27];
 for(unsigned id=1;id<=9;id++){
  memset(p,(int)id,sizeof p);p[0]=(uint8_t)id;p[1]=0;
  memset(&r,0x5a,sizeof r);unsigned slot=h.next;
  assert(ec_pd_hash_command(&h,0x111,0,p,sizeof p,&r)&&!r.result&&!r.size);
  assert(!memcmp(h.entry[slot],p,27)&&h.next==id%4);
  for(unsigned i=0;i<248;i++)assert(r.data[i]==0x5a);
 }
 unsigned cursor=h.next;memset(p,0xa5,sizeof p);p[0]=8;p[1]=0;
 assert(ec_pd_hash_command(&h,0x111,0,p,27,&r)&&h.next==cursor&&!memcmp(h.entry[3],p,27));
 struct ec_pd_hash saved=h;memset(p,0,sizeof p);assert(ec_pd_hash_command(&h,0x111,0,p,27,&r)&&r.result==3&&!memcmp(&saved,&h,sizeof h));
 struct ec_packet_reply old=r;for(unsigned n=0;n<27;n++)assert(!ec_pd_hash_command(&h,0x111,0,p,n,&r));
 assert(!ec_pd_hash_command(&h,0x112,0,p,27,&r)&&!memcmp(&old,&r,sizeof r)&&!memcmp(&saved,&h,sizeof h));
 for(unsigned v=1;v<256;v++)assert(ec_pd_hash_command(&h,0x111,(uint8_t)v,NULL,0,&r)&&r.result==6&&!r.size&&!memcmp(&saved,&h,sizeof h));
 h.next=4;saved=h;assert(!ec_pd_hash_command(&h,0x111,0,p,27,&r)&&!memcmp(&saved,&h,sizeof h));
 ec_pd_hash_init(&h);assert(!h.next);for(unsigned i=0;i<4;i++)for(unsigned j=0;j<27;j++)assert(!h.entry[i][j]);
 puts("EC PD hash cache insertion, exact replacement, cyclic eviction, retained replies and invalid input passed");return 0;
}
