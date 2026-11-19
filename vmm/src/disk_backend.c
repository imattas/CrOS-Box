#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "disk_backend.h"
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#ifdef _WIN32
#include <io.h>
#endif

static bool valid(const struct disk_backend *d,uint64_t offset,size_t count) {
    return d && d->fd>=0 && count && offset<=d->size && count<=d->size-offset &&
        offset<=INT64_MAX && count<=(uint64_t)INT64_MAX-offset;
}

static bool transfer(const struct disk_backend *d,uint64_t offset,
                     void *buffer,size_t count,bool write_data) {
    if(!buffer || !valid(d,offset,count) || (write_data&&!d->writable))return false;
    unsigned char *p=buffer;
    while(count) {
        /* Bound OS count arguments and permit short successful system calls. */
        size_t chunk=count>1024*1024?1024*1024:count;
        ssize_t done;
        do {
#ifdef _WIN32
            if(_lseeki64(d->fd,(__int64)offset,SEEK_SET)<0)return false;
            done=write_data?_write(d->fd,p,(unsigned)chunk):_read(d->fd,p,(unsigned)chunk);
#else
            done=write_data?pwrite(d->fd,p,chunk,(off_t)offset):pread(d->fd,p,chunk,(off_t)offset);
#endif
        } while(done<0 && errno==EINTR);
        if(done<=0 || (size_t)done>chunk)return false;
        p+=(size_t)done;offset+=(size_t)done;count-=(size_t)done;
    }
    return true;
}

bool disk_backend_read(const struct disk_backend *d,uint64_t offset,void *p,size_t n) {
    return transfer(d,offset,p,n,false);
}
bool disk_backend_write(const struct disk_backend *d,uint64_t offset,const void *p,size_t n) {
    return transfer(d,offset,(void *)p,n,true);
}
bool disk_backend_flush(const struct disk_backend *d) {
    if(!d || d->fd<0)return false;
    int result;
    do {
#ifdef _WIN32
        result=_commit(d->fd);
#else
        result=fsync(d->fd);
#endif
    } while(result<0 && errno==EINTR);
    return result==0;
}
