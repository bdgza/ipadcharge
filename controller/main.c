#include "shared.h"
#include "battery.h"
#include <dlfcn.h>
#include <fcntl.h>
#include <mach/kern_return.h>
#include <math.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <errno.h>
#include <unistd.h>

typedef kern_return_t (*Create)(CFStringRef,CFStringRef,CFStringRef,CFStringRef,CFStringRef,CFTimeInterval,CFStringRef,uint32_t*);
typedef kern_return_t (*Release)(uint32_t);
typedef CFDictionaryRef (*Properties)(uint32_t);
static volatile sig_atomic_t quitting;
static void stop(int sig){ (void)sig; quitting=1; }
int main(void){
    if(mkdir(RUNDIR,0755) && errno!=EEXIST)return 1;
    int lock=open(RUNDIR "/owner",O_RDWR|O_CREAT,0600);
    if(lock<0 || flock(lock,LOCK_EX|LOCK_NB))return 1;
    signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGHUP,stop);
#ifdef CONTROLLER_FIXTURE
    void *kit=dlopen(NULL,RTLD_LAZY);
#else
    void *kit=dlopen("/System/Library/Frameworks/IOKit.framework/IOKit",RTLD_LAZY);
#endif
    Create create=kit?(Create)dlsym(kit,"IOPMAssertionCreateWithDescription"):NULL;
    Release release=kit?(Release)dlsym(kit,"IOPMAssertionRelease"):NULL;
    Properties props=kit?(Properties)dlsym(kit,"IOPMAssertionCopyProperties"):NULL;
    Status s={.session=pending_start()};
    if(!s.session)s.session=arc4random_uniform(UINT32_MAX)+1;
    Config last={0};
    double next=0,deadline=0,previous=NAN;
    uint32_t id=0;
    bool held=false,failed=false;
    while(!quitting){
        Config c;
        int invalid=config_read(&c);
        bool enabled=!invalid && c.session==s.session;
        const char *msg=NULL;
        if(!enabled && !held)failed=false;
        double now=monotime();
        bool want=held;
        if(invalid)msg="Invalid configuration";
        else if(!enabled){want=false;msg="Management disabled";}
        else if(failed){want=false;msg=s.message;}
        else if(!create || !release || !props){failed=true;msg="Assertion API unavailable";}
        else if(now>=next || memcmp(&last,&c,sizeof c) || (held && now>=deadline)){
            RegistrySample r={0}; Battery b;
            if(read_registry(&r)){failed=true;msg="Battery read failed";}
            else{
                decode_battery(&r,&b,&previous);CFRelease(r.properties);
                double age=r.read_time-b.update_time;
                if(b.external==READING_NO){want=false;msg="Power disconnected";}
                else if(b.external!=READING_YES || !isfinite(b.display_percent) || !(age>=0 && age<=45)
                        || !strcmp(b.snapshot_sequence,"regressed") || fabs(r.iops_remaining-b.reported_percent)>1){
                    failed=true;msg="Unreliable battery measurement";
                }else{want=want_hold(held,b.display_percent,c);msg=want?"Inhibition requested":"Apple-managed charging";}
            }
            next=now+c.interval;
        }
        if(held && (!want || failed || invalid || now>=deadline)){
            if(release(id)){failed=true;msg="Release failed; awaiting expiry";}
            else held=false;
        }
        if(enabled && !failed && want && !held){
            if(create(CFSTR("ChargeInhibit"),CFSTR("iPadCharge controller"),NULL,NULL,NULL,120,CFSTR("TimeoutActionRelease"),&id)){
                failed=true;msg="Assertion creation failed";
            }else{held=true;deadline=monotime()+75;}
        }
        if(held && !failed){
            CFDictionaryRef p=props(id);
            CFNumberRef level=p?CFDictionaryGetValue(p,CFSTR("AssertLevel")):NULL;
            int n=0;
            if(!level || CFGetTypeID(level)!=CFNumberGetTypeID() || !CFNumberGetValue(level,kCFNumberIntType,&n) || n<=0){
                failed=true;msg="Cannot verify owned assertion";
                if(!release(id))held=false;
            }
            if(p)CFRelease(p);
        }
        if(!enabled && !held)failed=false;
        s.enabled=enabled && !failed;s.held=held;
        if(msg && msg!=s.message)snprintf(s.message,sizeof s.message,"%s",msg);
        if(!s.message[0])snprintf(s.message,sizeof s.message,"Management disabled");
        if(status_write(s))break;
        last=c;
        sleep(1);
    }
    int rc=held && release(id);
    unlink(RUNDIR "/status");close(lock);return rc;
}
