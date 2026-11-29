#define main controller_entry
#include "../controller/main.c"
#undef main
#include <assert.h>
static int mode, releases;
static int mock_release(uint32_t id){assert(id==42);releases++;return 0;}
static int inventory(CFDictionaryRef *out){
    if(mode==4)return 1;
    if(mode==5){*out=NULL;return 0;}
    int pid=getpid(),other=pid+1,level=mode==1?0:255,id=42;
    CFNumberRef key=CFNumberCreate(NULL,kCFNumberIntType,mode==3?&other:&pid);
    CFNumberRef l=CFNumberCreate(NULL,kCFNumberIntType,&level);
    CFNumberRef number=CFNumberCreate(NULL,kCFNumberIntType,&id);
    const void *keys[]={CFSTR("AssertType"),CFSTR("AssertName"),CFSTR("AssertLevel"),CFSTR("AssertionId")},
        *values[]={CFSTR("ChargeInhibit"),mode==2?CFSTR("unrelated"):CFSTR("iPadCharge controller"),l,number};
    CFDictionaryRef row=CFDictionaryCreate(NULL,keys,values,4,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    const void *rows[]={row};
    CFArrayRef array=CFArrayCreate(NULL,rows,1,&kCFTypeArrayCallBacks);
    const void *k[]={key},*v[]={array};
    *out=CFDictionaryCreate(NULL,k,v,1,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    CFRelease(key);CFRelease(l);CFRelease(number);CFRelease(row);CFRelease(array);return 0;
}
int main(void){
    assert(owned_count(inventory,mock_release)==1 && releases==1);
    mode=1;assert(owned_count(inventory,mock_release)==0 && releases==1);
    mode=2;assert(owned_count(inventory,mock_release)==1 && releases==1);
    mode=3;assert(owned_count(inventory,mock_release)==0 && releases==1);
    mode=5;assert(owned_count(inventory,mock_release)==0 && releases==1);
    mode=4;assert(owned_count(inventory,mock_release)==-1 && releases==1);
}
