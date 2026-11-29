/* These standard symbols are missing from the legacy ARMv7 linker stub. */
#include <stddef.h>
void *memset(void *dst,int value,size_t count){
    volatile unsigned char *p=dst;
    while(count--)*p++=(unsigned char)value;
    return dst;
}
int strcmp(const char *a,const char *b){
    while(*a && *a==*b){++a;++b;}
    return (unsigned char)*a-(unsigned char)*b;
}
int memcmp(const void *a,const void *b,size_t n){
    const unsigned char *x=a,*y=b;
    while(n--){if(*x!=*y)return *x-*y;++x;++y;}
    return 0;
}
void *memcpy(void *dst,const void *src,size_t count){
    volatile unsigned char *d=dst;
    const unsigned char *s=src;
    while(count--)*d++=*s++;
    return dst;
}
