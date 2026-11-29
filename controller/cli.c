#include "shared.h"
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc,char **argv){
    if(argc<2)goto usage;
    Status s={0}; bool online=!status_read(&s);
    if(!strcmp(argv[1],"status") && argc==2){
        if(!online){puts("Controller offline");return 1;}
        printf("%s (enabled=%d, assertion held=%d)\n",s.message,s.enabled,s.held);return 0;
    }
    if(!strcmp(argv[1],"config") && argc==2){
        Config c;if(config_read(&c))return 1;
        printf("Lower %d%%, upper %d%%, interval %d seconds\n",c.low,c.high,c.interval);return 0;
    }
    int value=0;
    if(!strcmp(argv[1],"low") || !strcmp(argv[1],"high") || !strcmp(argv[1],"interval")){
        if(argc!=3 || !argv[2][0])goto usage;
        char *end;long n=strtol(argv[2],&end,10);
        if(*end || n<0 || n>120)goto usage;
        value=(int)n;
    }else if(argc!=2 || (strcmp(argv[1],"enable") && strcmp(argv[1],"disable") && strcmp(argv[1],"defaults") && strcmp(argv[1],"restore")))goto usage;
    if(!getuid() && (setgid(501) || setuid(501)))return 1;
    if(!strcmp(argv[1],"enable") ? request_start() : config_edit(argv[1],value,online?s.session:0)){fputs("Configuration update failed\n",stderr);return 1;}
    puts("Preference saved");return 0;
usage:
    fputs("ipadchargectl status|config|low N|high N|interval N|enable|disable|defaults|restore\n",stderr);return 2;
}
