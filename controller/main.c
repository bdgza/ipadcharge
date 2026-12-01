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
typedef kern_return_t (*ByProcess)(CFDictionaryRef*);
static void event(const char *action,uint32_t id,int rc);
static int owned_count(ByProcess copy,Release cleanup){
    if(!copy)return -1;
    CFDictionaryRef all=NULL;
    int rc=copy(&all);
    if(rc){event("inventory-query-failed",0,rc);if(all)CFRelease(all);return -1;}
    /* iOS can return success with no dictionary when the assertion set is empty. */
    if(!all){event("inventory-empty",0,0);return 0;}
    if(CFGetTypeID(all)!=CFDictionaryGetTypeID()){CFRelease(all);return -1;}
    int pid=getpid(),count=0;
    CFNumberRef key=CFNumberCreate(NULL,kCFNumberIntType,&pid);
    CFArrayRef entries=CFDictionaryGetValue(all,key);
    if(entries && CFGetTypeID(entries)!=CFArrayGetTypeID())count=-1;
    else if(entries)for(CFIndex i=0;i<CFArrayGetCount(entries);i++){
        CFDictionaryRef entry=CFArrayGetValueAtIndex(entries,i);
        if(CFGetTypeID(entry)!=CFDictionaryGetTypeID()){count=-1;break;}
        CFTypeRef type=CFDictionaryGetValue(entry,CFSTR("AssertType"));
        if(!type || !CFEqual(type,CFSTR("ChargeInhibit")))continue;
        CFNumberRef level=CFDictionaryGetValue(entry,CFSTR("AssertLevel"));
        int value;
        if(!level || CFGetTypeID(level)!=CFNumberGetTypeID() ||
           !CFNumberGetValue(level,kCFNumberIntType,&value)){count=-1;break;}
        if(!value)continue;
        count++;
        CFNumberRef logged_id=CFDictionaryGetValue(entry,CFSTR("AssertionId"));
        int64_t logged=0;
        if(logged_id && CFGetTypeID(logged_id)==CFNumberGetTypeID())
            CFNumberGetValue(logged_id,kCFNumberSInt64Type,&logged);
        event("inventory-active-owned",(uint32_t)logged,value);
        CFTypeRef name=CFDictionaryGetValue(entry,CFSTR("AssertName"));
        CFNumberRef number=CFDictionaryGetValue(entry,CFSTR("AssertionId"));
        int64_t identifier;
        if(cleanup && name && CFEqual(name,CFSTR("iPadCharge controller")) &&
           number && CFGetTypeID(number)==CFNumberGetTypeID() &&
           CFNumberGetValue(number,kCFNumberSInt64Type,&identifier) &&
           identifier>0 && identifier<=UINT32_MAX){
            int result=cleanup((uint32_t)identifier);
            event("cleanup-owned",(uint32_t)identifier,result);
        }
    }
    CFRelease(key);CFRelease(all);return count;
}
static void event(const char *action,uint32_t id,int rc){
    struct stat st;
    if(!stat(RUNDIR "/events.log",&st) && st.st_size>131072)
        rename(RUNDIR "/events.log",RUNDIR "/events.previous.log");
    FILE *f=fopen(RUNDIR "/events.log","a");
    if(f){fprintf(f,"%ld %s id=%u result=0x%08x\n",(long)time(NULL),action,id,(unsigned)rc);fclose(f);}
}

/* A whole-percent plateau is valid. Driver age bounds reused snapshots. */
static const char *measurement_rejection(const RegistrySample *r,const Battery *b){
    double age=r->read_time-b->update_time;
    if(b->external!=READING_YES)return "measurement rejected: external power unknown";
    if(!isfinite(b->display_percent))return "measurement rejected: display percentage missing";
    if(!isfinite(b->update_time))return "measurement rejected: driver time missing";
    if(age<0)return "measurement rejected: driver time in future";
    if(age>60)return "measurement rejected: driver snapshot older than 60 seconds";
    if(!strcmp(b->snapshot_sequence,"regressed"))return "measurement rejected: driver time regressed";
    if(isfinite(r->iops_remaining) && isfinite(b->reported_percent) &&
       fabs(r->iops_remaining-b->reported_percent)>1)
        return "measurement rejected: IOPS and reported percentage disagree";
    return NULL;
}
static bool monitoring_expired(double now,double last_good){
    return now-last_good>=600;
}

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
    ByProcess by_process=kit?(ByProcess)dlsym(kit,"IOPMCopyAssertionsByProcess"):NULL;
    Properties props=kit?(Properties)dlsym(kit,"IOPMAssertionCopyProperties"):NULL;
    Status s={.session=pending_start()};
    if(!s.session)s.session=arc4random_uniform(UINT32_MAX)+1;
    Config last={0};
    double next=0,deadline=0,previous=NAN;
    double normal_since=monotime(), observe_next=0, last_stamp=NAN;
    int fresh_updates=0;
    char observation[128]="Normal charging requested";
    uint32_t id=0;
    bool held=false,failed=false,renewing=false;
    unsigned retry=0;
    double clear_wait=0,last_good=monotime();
    bool measurement_bad=false;
    const char *measurement_warning="Measurement unavailable; retrying";
    while(!quitting){
        Config c;
        int invalid=config_read(&c);
        unsigned request=pending_start();
        if(request && !invalid && request==c.session)retry=request;
        if(retry && !held){
            int remaining=owned_count(by_process,release);
            if(remaining==0){
                held=false;failed=false;renewing=false;s.session=retry;retry=0;next=0;
                last_good=monotime();measurement_bad=false;
                event("cleanup-confirmed",0,0);
            }
        }
        bool enabled=!invalid && c.session==s.session;
        const char *msg=NULL;
        if(!enabled && !held)failed=false;
        double now=monotime();
        bool want=held || renewing;
        if(invalid)msg="Invalid configuration";
        else if(!enabled){want=false;msg="Management disabled";}
        else if(failed){want=false;msg=s.message;}
        else if(!create || !release || !props || !by_process){failed=true;msg="Assertion API unavailable";}
        else if(now>=next || memcmp(&last,&c,sizeof c)){
            RegistrySample r={0}; Battery b;
            const char *reason=NULL;
            double candidate=previous;
            if(read_registry(&r))reason="measurement rejected: registry read failed";
            else{
                decode_battery(&r,&b,&candidate);CFRelease(r.properties);
                if(b.external==READING_NO){
                    want=false;measurement_bad=false;msg="Power disconnected";
                    last_good=now;
                }else{
                    reason=measurement_rejection(&r,&b);
                    if(!reason){
                        previous=candidate;
                        last_good=now-(r.read_time-b.update_time);
                        measurement_bad=false;
                        want=want_hold(held || renewing,b.display_percent,c);
                        msg=want?"Inhibition requested":"Normal charging requested";
                    }
                }
            }
            if(reason){
                event(reason,0,0);
                measurement_bad=true;measurement_warning=reason;msg=reason;
            }
            next=now+c.interval;
        }
        /* Measurement loss is recoverable. Assertion faults still latch separately. */
        if(enabled && !failed && measurement_bad){
            msg=measurement_warning;
            if(monitoring_expired(now,last_good)){
                want=false;renewing=false;
                msg="Monitoring lost; inhibition released; retrying";
            }
        }
        if(!want || failed || invalid)renewing=false;
        if(held && (!want || failed || invalid || now>=deadline)){
            int result=release(id);event("release",id,result);
            if(result){failed=true;msg="Release failed; awaiting expiry";}
            else {held=false;renewing=want && !failed && enabled;clear_wait=monotime()+3;if(!enabled)failed=false;normal_since=monotime();observe_next=0;fresh_updates=0;last_stamp=NAN;}
        }
        if(enabled && !failed && want && !held){
            int count=owned_count(by_process,NULL);
            event("precreate-owned",0,count);
            if(count>0 && now<clear_wait){renewing=true;msg="Waiting for released assertion to clear";}
            else if(count!=0){
                failed=true;renewing=false;
                msg=count<0?"Assertion inventory unavailable; control stopped":"Unexpected owned assertion; toggle off to clean up";
            }
            else {
            int result=create(CFSTR("ChargeInhibit"),CFSTR("iPadCharge controller"),NULL,NULL,NULL,120,CFSTR("TimeoutActionRelease"),&id);
            event("create",id,result);
            if(result){
                failed=true;msg="Assertion creation failed";
            }else{held=true;renewing=false;deadline=monotime()+75;msg="Inhibition requested";}
            }
        }
        if(held && !failed){
            CFDictionaryRef p=props(id);
            CFNumberRef level=p?CFDictionaryGetValue(p,CFSTR("AssertLevel")):NULL;
            int n=0;
            if(!level || CFGetTypeID(level)!=CFNumberGetTypeID() || !CFNumberGetValue(level,kCFNumberIntType,&n) || n<=0){
                failed=true;msg="Cannot verify owned assertion";
                int result=release(id);event("verification-release",id,result);
                if(!result)held=false;
            }
            if(p)CFRelease(p);
        }
        if(!held && !failed && now>=observe_next){
            int count=owned_count(by_process,(!enabled || failed)?release:NULL);
            event("remaining-owned",0,count);
            if(count!=0){
                if(count>0 && now<clear_wait)msg="Waiting for released assertion to clear";
                else {failed=true;msg="Cannot verify all inhibitions released";}
            }
            else{
                RegistrySample r={0};Battery b;
                if(read_registry(&r))snprintf(observation,sizeof observation,"Charging observation unavailable");
                else{
                    decode_battery(&r,&b,NULL);CFRelease(r.properties);
                    double age=r.read_time-b.update_time;
                    if(b.update_time!=last_stamp && age>=0 && age<=45){
                        fresh_updates++;last_stamp=b.update_time;
                    }
                    if(b.external==READING_NO)snprintf(observation,sizeof observation,"Power disconnected");
                    else if(!(age>=0 && age<=45) || !isfinite(b.current_ma))
                        snprintf(observation,sizeof observation,"Charging observation unavailable");
                    else if(b.current_ma>0)
                        snprintf(observation,sizeof observation,"Charging observed (%+.0f mA)",b.current_ma);
                    else if(now-normal_since>=45 && fresh_updates>=2)
                        snprintf(observation,sizeof observation,"Warning: no charge; check adapter/load/temperature");
                    else snprintf(observation,sizeof observation,"Inhibition clear; awaiting charge");
                    if(isfinite(b.current_ma))event("observed-current-mA",0,(int)b.current_ma);
                }
            }
            observe_next=now+5;
        }
        if(!held && !failed && !renewing && !measurement_bad)msg=observation;
        char disabled[128];
        if(!enabled && !held && !failed){
            snprintf(disabled,sizeof disabled,"Management disabled; %.95s",observation);
            msg=disabled;
        }
        s.enabled=enabled && !failed;s.held=held;
        if(msg && msg!=s.message){
            if(strcmp(msg,s.message))event(msg,id,held);
            snprintf(s.message,sizeof s.message,"%s",msg);
        }
        if(!s.message[0])snprintf(s.message,sizeof s.message,"Management disabled");
        if(status_write(s))break;
        last=c;
        sleep(1);
    }
    int rc=held && release(id);
    event("shutdown-release",id,rc);
    unlink(RUNDIR "/status");close(lock);return rc;
}
