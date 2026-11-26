#include "shared.h"
#include <mach/mach_time.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/sysctl.h>

Config defaults(void) { return (Config){40,65,30,0}; }
bool valid(Config c) { return c.low>=0 && c.low<c.high && c.high<=100 && c.interval>=1 && c.interval<=120; }
bool want_hold(bool held,double p,Config c) { return p>=c.high || (held && p>c.low); }
double monotime(void) {
    mach_timebase_info_data_t scale;
    mach_timebase_info(&scale);
    return (double)mach_absolute_time()*scale.numer/scale.denom/1e9;
}
int config_read(Config *c) {
    *c=defaults();
    int fd=open(PREFDIR "/config",O_RDONLY|O_NONBLOCK|O_NOFOLLOW);
    if(fd<0)return errno==ENOENT?0:-1;
    struct stat st;
    if(fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size>96){close(fd);return -1;}
    FILE *f=fdopen(fd,"r");
    if(!f){close(fd);return -1;}
    char extra;
    int n=fscanf(f,"%d %d %d %u %c",&c->low,&c->high,&c->interval,&c->session,&extra);
    fclose(f);
    return n==4 && valid(*c)?0:-1;
}
static int replace(const char *path,const char *content) {
    char tmp[256];
    snprintf(tmp,sizeof tmp,"%s.XXXXXX",path);
    int fd=mkstemp(tmp);
    if(fd<0)return -1;
    size_t len=strlen(content);
    int ok=write(fd,content,len)==(ssize_t)len && !fchmod(fd,0644);
    if(close(fd) || !ok || rename(tmp,path)){unlink(tmp);return -1;}
    return 0;
}
long boot_time(void){
    struct timeval boot;
    size_t size=sizeof boot;
    int mib[]={CTL_KERN,KERN_BOOTTIME};
    return sysctl(mib,2,&boot,&size,NULL,0)==0 ? boot.tv_sec : 0;
}

/* The request wakes launchd. Its nonce authorizes just this controller lifetime. */
int request_start(void){
    unsigned nonce=arc4random_uniform(UINT32_MAX)+1;
    long boot=boot_time();
    if(!boot || config_edit("enable",0,nonce))return -1;
    char line[96];
    snprintf(line,sizeof line,"%u %ld %ld\n",nonce,boot,(long)time(NULL));
    return replace(PREFDIR "/wake",line);
}
unsigned pending_start(void){
    int fd=open(PREFDIR "/wake",O_RDONLY|O_NONBLOCK|O_NOFOLLOW);
    if(fd<0)return 0;
    struct stat st;
    char line[96]={0};
    ssize_t len=-1;
    if(!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_size<sizeof line)
        len=read(fd,line,sizeof line-1);
    close(fd);
    unsigned nonce=0;
    long boot,stamp;
    if(len<=0 || sscanf(line,"%u %ld %ld",&nonce,&boot,&stamp)!=3 ||
       !boot || boot!=boot_time() || stamp>time(NULL) || time(NULL)-stamp>20)return 0;
    /* Only a fresh request can start an owner. Never replay after a crash. */
    if(unlink(PREFDIR "/wake"))return 0;
    return nonce;
}
int config_edit(const char *cmd,int value,unsigned session) {
    int fd=open(PREFDIR "/lock",O_RDWR|O_CREAT|O_NOFOLLOW,0600);
    if(fd<0)return -1;
    int rc=-1;
    if(!flock(fd,LOCK_EX)){
        Config c;
        int bad=config_read(&c);
        if(!strcmp(cmd,"defaults"))c=defaults();
        else if(bad)goto done;
        else if(!strcmp(cmd,"low"))c.low=value;
        else if(!strcmp(cmd,"high"))c.high=value;
        else if(!strcmp(cmd,"interval"))c.interval=value;
        else if(!strcmp(cmd,"enable") && session)c.session=session;
        else if(!strcmp(cmd,"disable") || !strcmp(cmd,"restore"))c.session=0;
        else goto done;
        if(valid(c)){
            char line[96];
            snprintf(line,sizeof line,"%d %d %d %u\n",c.low,c.high,c.interval,c.session);
            rc=replace(PREFDIR "/config",line);
        }
    }
done:
    close(fd);return rc;
}
int status_read(Status *s){
    FILE *f=fopen(RUNDIR "/status","r");
    if(!f)return -1;
    int n=fscanf(f,"%u %ld %d %d %127[^\n]",&s->session,&s->stamp,&s->enabled,&s->held,s->message);
    fclose(f);
    return n==5 && s->session && labs((long)time(NULL)-s->stamp)<=5?0:-1;
}
int status_write(Status s){
    char buf[256];
    snprintf(buf,sizeof buf,"%u %ld %d %d %s\n",s.session,(long)time(NULL),s.enabled,s.held,s.message);
    return replace(RUNDIR "/status",buf);
}
