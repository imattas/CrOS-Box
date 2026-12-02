#include "disk_backend.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void) {
    FILE *file=tmpfile();assert(file);
    unsigned char original[1024],buffer[1024],replacement[512];
    memset(original,0x5a,sizeof original);memset(replacement,0xa7,sizeof replacement);
    assert(fwrite(original,1,sizeof original,file)==sizeof original);
    assert(fflush(file)==0);
    struct disk_backend disk={fileno(file),sizeof original,false};
    assert(disk_backend_read(&disk,512,buffer,512));
    assert(!memcmp(buffer,original+512,512));
    assert(!disk_backend_write(&disk,0,replacement,512));
    assert(disk_backend_read(&disk,0,buffer,1024));
    assert(!memcmp(buffer,original,1024));
    assert(!disk_backend_read(&disk,1024,buffer,1));
    assert(!disk_backend_read(&disk,UINT64_MAX,buffer,1));
    assert(!disk_backend_read(&disk,0,NULL,1));
    assert(!disk_backend_read(NULL,0,buffer,1));
    disk.writable=true;
    assert(!disk_backend_write(&disk,513,replacement,512));
    assert(disk_backend_read(&disk,0,buffer,1024));
    assert(!memcmp(buffer,original,1024));
    assert(disk_backend_write(&disk,512,replacement,512));
    assert(disk_backend_flush(&disk));
    assert(disk_backend_read(&disk,0,buffer,1024));
    assert(!memcmp(buffer,original,512));
    assert(!memcmp(buffer+512,replacement,512));
    /* Advertised capacity cannot turn a short host file into a successful read. */
    disk.size=2048;
    assert(!disk_backend_read(&disk,512,buffer,1024));
    size_t large_size=2*1024*1024+512;
    unsigned char *large=malloc(large_size),*readback=malloc(large_size);
    assert(large && readback);
    for(size_t i=0;i<large_size;i++)large[i]=(unsigned char)(i*37+i/1024);
    disk.size=large_size;
    assert(disk_backend_write(&disk,0,large,large_size));
    assert(disk_backend_flush(&disk));
    assert(disk_backend_read(&disk,0,readback,large_size));
    assert(!memcmp(large,readback,large_size));
    free(large);free(readback);
    disk.size=UINT64_MAX;
    assert(!disk_backend_read(&disk,INT64_MAX,buffer,1));
    assert(!disk_backend_write(&disk,UINT64_MAX-1,replacement,512));
    int closed=dup(disk.fd);assert(closed>=0);assert(close(closed)==0);
    disk.fd=closed;
    assert(!disk_backend_read(&disk,0,buffer,1));
    assert(!disk_backend_write(&disk,0,replacement,1));
    assert(!disk_backend_flush(&disk));
    /* Invalid descriptors must not become successful device completions. */
    disk.fd=-1;
    assert(!disk_backend_read(&disk,0,buffer,1));
    assert(!disk_backend_write(&disk,0,replacement,1));
    assert(!disk_backend_flush(&disk));
    assert(fclose(file)==0);
    puts("disk backend bounds, readonly and failure tests passed");
    return 0;
}
