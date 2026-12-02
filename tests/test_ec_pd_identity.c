#include "ec_pd_identity.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void){
 struct ec_pd_identity e;ec_pd_identity_init(&e);uint8_t port=0,hash[20];
 for(unsigned i=0;i<20;i++)hash[i]=(uint8_t)(i*11);
 struct ec_packet_reply r;memset(&r,0x5a,sizeof r);
 assert(ec_pd_identity_command(&e,0x112,0,&port,1,&r)&&!r.result&&r.size==27);
 assert(!r.data[0]&&!r.data[1]&&r.data[22]==0x5a&&!r.data[23]);
 for(unsigned i=2;i<22;i++)assert(r.data[i]==0x5a);
 assert(ec_pd_identity_store(&e,1,0xbeef,hash,2));port=1;
 assert(ec_pd_identity_command(&e,0x112,0,&port,1,&r)&&r.data[0]==0xef&&r.data[1]==0xbe);
 assert(!memcmp(r.data+2,hash,20)&&r.data[22]==0x5a&&r.data[23]==2);
 for(unsigned i=24;i<27;i++)assert(!r.data[i]);
 assert(ec_pd_identity_forget(&e,1));memset(r.data,0x77,sizeof r.data);
 assert(ec_pd_identity_command(&e,0x112,0,&port,1,&r)&&!r.data[0]&&!r.data[1]&&r.data[23]==2);
 for(unsigned i=2;i<23;i++)assert(r.data[i]==0x77);
 port=0;assert(ec_pd_identity_command(&e,0x112,0,&port,1,&r)&&!r.data[23]);
 struct ec_pd_identity saved=e;
 assert(!ec_pd_identity_store(&e,2,1,hash,1)&&!ec_pd_identity_store(&e,0,1,NULL,1));
 assert(!ec_pd_identity_forget(&e,2)&&!memcmp(&e,&saved,sizeof e));
 for(unsigned p=2;p<256;p++){port=(uint8_t)p;assert(ec_pd_identity_command(&e,0x112,0,&port,1,&r)&&r.result==3&&!r.size);}
 for(unsigned v=1;v<256;v++)assert(ec_pd_identity_command(&e,0x112,(uint8_t)v,NULL,0,&r)&&r.result==6&&!r.size);
 memset(&r,0x5a,sizeof r);struct ec_packet_reply old=r;
 assert(!ec_pd_identity_command(&e,0x112,0,NULL,0,&r));
 assert(!ec_pd_identity_command(&e,0x112,0,NULL,1,&r));
 assert(!ec_pd_identity_command(&e,0x112,0,&port,249,&r));
 assert(!ec_pd_identity_command(&e,0x111,0,&port,1,&r));
 assert(!memcmp(&r,&old,sizeof r)&&!memcmp(&e,&saved,sizeof e));
 ec_pd_identity_init(&e);assert(!e.port[1].device_id&&!e.port[1].image);
 puts("PD identity cold state, records, invalidation, isolation and request bounds passed");return 0;
}
