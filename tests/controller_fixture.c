/* Linked only into the test daemon. No power-management calls leave this process. */
#include "battery.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <math.h>

int read_registry(RegistrySample *r){
    FILE *f=fopen("sample","r");
    int p, external, age, reported, current;
    if(!f)return 1;
    int count=fscanf(f,"%d %d %d %d %d",&p,&external,&age,&reported,&current);
    fclose(f);
    if(count<4)return 1;
    r->properties=CFDictionaryCreateMutable(NULL,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    if(count==5){
        CFNumberRef n=CFNumberCreate(NULL,kCFNumberIntType,&current);
        CFDictionarySetValue(r->properties,CFSTR("InstantAmperage"),n);CFRelease(n);
    }
    r->read_time=time(NULL);r->iops_remaining=p<0?NAN:p;
    int vals[]={external,age,reported};
    CFStringRef keys[]={CFSTR("ExternalConnected"),CFSTR("TestAge"),CFSTR("CurrentCapacity")};
    for(int i=0;i<3;i++){
        CFNumberRef n=CFNumberCreate(NULL,kCFNumberIntType,&vals[i]);
        CFDictionarySetValue(r->properties,keys[i],n);CFRelease(n);
    }
    int max=100, stamp=r->read_time-age;
    CFNumberRef n=CFNumberCreate(NULL,kCFNumberIntType,&max);
    CFDictionarySetValue(r->properties,CFSTR("MaxCapacity"),n);CFRelease(n);
    n=CFNumberCreate(NULL,kCFNumberIntType,&stamp);
    CFDictionarySetValue(r->properties,CFSTR("UpdateTime"),n);CFRelease(n);
    return 0;
}
int IOPMAssertionCreateWithDescription(CFStringRef t,CFStringRef name,CFStringRef a,CFStringRef b,CFStringRef c,double timeout,CFStringRef action,uint32_t *id){
    if(!CFEqual(t,CFSTR("ChargeInhibit")) || timeout!=120 || !CFEqual(action,CFSTR("TimeoutActionRelease")) || !access("create-error",F_OK))return 1;
    *id=321;FILE *f=fopen("held","w");fclose(f);return 0;
}
int IOPMAssertionRelease(uint32_t id){
    if(id!=321 || !access("release-error",F_OK) || unlink("held"))return 1;
    if(!access("delay-inventory",F_OK)){FILE *f=fopen("delayed-row","w");fclose(f);}
    return 0;
}
CFDictionaryRef IOPMAssertionCopyProperties(uint32_t id){
    if(id!=321 || access("held",F_OK))return NULL;
    int level=255;CFNumberRef n=CFNumberCreate(NULL,kCFNumberIntType,&level);
    const void *k[]={CFSTR("AssertLevel")}, *v[]={n};
    CFDictionaryRef d=CFDictionaryCreate(NULL,k,v,1,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    CFRelease(n);return d;
}

int IOPMCopyAssertionsByProcess(CFDictionaryRef *out){
    CFMutableDictionaryRef d=CFDictionaryCreateMutable(NULL,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    if(!access("held",F_OK) || !access("delayed-row",F_OK)){
        int pid=getpid();CFNumberRef key=CFNumberCreate(NULL,kCFNumberIntType,&pid);
        int level=255;int identifier=321;
        CFNumberRef l=CFNumberCreate(NULL,kCFNumberIntType,&level);
        CFNumberRef id=CFNumberCreate(NULL,kCFNumberIntType,&identifier);
        const void *keys[]={CFSTR("AssertType"),CFSTR("AssertLevel"),CFSTR("AssertName"),CFSTR("AssertionId")},
                   *values[]={CFSTR("ChargeInhibit"),l,CFSTR("iPadCharge controller"),id};
        CFDictionaryRef row=CFDictionaryCreate(NULL,keys,values,4,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
        const void *rows[]={row};
        CFArrayRef a=CFArrayCreate(NULL,rows,1,&kCFTypeArrayCallBacks);
        CFDictionarySetValue(d,key,a);CFRelease(a);CFRelease(row);CFRelease(key);CFRelease(l);CFRelease(id);
    }
    unlink("delayed-row");
    if(access("held",F_OK) && !access("empty-inventory",F_OK)){
        CFRelease(d);*out=NULL;return 0;
    }
    *out=d;return 0;
}
