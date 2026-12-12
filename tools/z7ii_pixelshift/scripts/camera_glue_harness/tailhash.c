/* SPDX-License-Identifier: MIT */
/* Hash the last N bytes of stdin (FNV-1a 64): DNG pixel data without the header. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
int main(int c,char**v){ size_t n=strtoull(v[1],0,10); unsigned char *b=malloc(n); size_t have=0,total=0; int ch;
 static unsigned char buf[1<<16]; size_t k;
 while((k=fread(buf,1,sizeof buf,stdin))>0){ for(size_t i=0;i<k;i++){ b[(total+i)%n]=buf[i]; } total+=k; }
 uint64_t h=1469598103934665603ull; for(size_t i=0;i<n;i++){ h^=b[(total+i)%n]; h*=1099511628211ull; }
 printf("total=%zu header=%zu pixel_fnv=%016llx\n",total,total-n,(unsigned long long)h); (void)have;(void)c; return 0; }
