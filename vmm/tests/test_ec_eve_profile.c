#include "ec_eve_profile.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv){
 assert(argc==2);size_t size=0x80000;unsigned char *data=malloc(size),*copy=malloc(size);assert(data&&copy);
 FILE *f=fopen(argv[1],"rb");assert(f);assert(fread(data,1,size,f)==size&&fgetc(f)==EOF);fclose(f);memcpy(copy,data,size);
 assert(ec_eve_image_supported(data,size)&&!memcmp(copy,data,size));
 assert(!ec_eve_image_supported(NULL,size));assert(!ec_eve_image_supported(data,0));
 assert(!ec_eve_image_supported(data,size-1));assert(!ec_eve_image_supported(data,size+1));
 size_t offsets[]={0,0x184,0x22000,0x40000,0x40144,0x7ffff};
 for(unsigned i=0;i<sizeof offsets/sizeof offsets[0];i++){
  data[offsets[i]]^=1;memcpy(copy,data,size);assert(!ec_eve_image_supported(data,size)&&!memcmp(copy,data,size));data[offsets[i]]^=1;
 }
 assert(ec_eve_image_supported(data,size));free(copy);free(data);
 puts("Exact Eve EC profile hash, size/null boundaries and modified-byte rejection passed");return 0;
}
