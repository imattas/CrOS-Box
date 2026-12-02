#include "ec_console.h"
#include <string.h>
static uint32_t next(uint32_t p){return (p+1)&(EC_CONSOLE_SIZE-1);}
static bool valid(const struct ec_console *c){
    return c&&c->snapshot_head<EC_CONSOLE_SIZE&&c->snapshot_tail<EC_CONSOLE_SIZE&&
        c->last_snapshot_head<EC_CONSOLE_SIZE&&c->head<EC_CONSOLE_SIZE&&
        c->next_snapshot_head<EC_CONSOLE_SIZE&&c->tail<EC_CONSOLE_SIZE;
}
void ec_console_init(struct ec_console *c){memset(c,0,sizeof *c);}
int ec_console_putc(struct ec_console *c,uint8_t ch){
    if(!valid(c))return -1;
    if(ch=='\n'&&ec_console_putc(c,'\r'))return 1;
    uint32_t head=next(c->head);
    if(head==c->tail)return 1;
    if(head==c->last_snapshot_head&&c->last_snapshot_head!=c->snapshot_head)
        c->last_snapshot_head=next(head);
    if(head==c->next_snapshot_head)c->next_snapshot_head=next(head);
    c->buf[c->head]=ch;c->head=head;return 0;
}
bool ec_console_drain(struct ec_console *c,size_t count){
    if(!valid(c)||count>((c->head-c->tail)&(EC_CONSOLE_SIZE-1)))return false;
    c->tail=(c->tail+(uint32_t)count)&(EC_CONSOLE_SIZE-1);return true;
}
bool ec_console_command(void *ctx,uint16_t cmd,uint8_t version,const uint8_t *p,size_t n,struct ec_packet_reply *r){
    struct ec_console *c=ctx;
    if(!valid(c)||!r||(cmd!=0x97&&cmd!=0x98)||(!p&&n)||n>EC_PACKET_DATA_MAX)return false;
    struct ec_packet_reply out=*r;out.result=0;out.size=0;
    if(version>(cmd==0x97?0:1))out.result=6;
    else if(cmd==0x97){
        c->snapshot_head=c->head;c->snapshot_tail=next(c->head);
        c->last_snapshot_head=c->next_snapshot_head;c->next_snapshot_head=c->head;
        while(c->snapshot_tail!=c->snapshot_head&&!c->buf[c->snapshot_tail])
            c->snapshot_tail=next(c->snapshot_tail);
    }else{
        if(version&&n<1)return false;
        if(version&&p[0]>1)out.result=3;
        else{
            uint32_t *tail=version&&p[0]==1?&c->last_snapshot_head:&c->snapshot_tail;
            if(*tail!=c->snapshot_head){
                while(*tail!=c->snapshot_head&&out.size<EC_PACKET_DATA_MAX-1){
                    if(c->buf[*tail])out.data[out.size++]=c->buf[*tail];
                    *tail=next(*tail);
                }
                out.data[out.size++]=0;
            }
        }
    }
    *r=out;return true;
}
