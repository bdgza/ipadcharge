#ifndef CHARGE_SHARED_H
#define CHARGE_SHARED_H
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifndef PREFDIR
#define PREFDIR "/var/mobile/Library/iPadCharge"
#endif
#ifndef RUNDIR
#define RUNDIR "/var/run/ipadcharge"
#endif
typedef struct { int low, high, interval; unsigned session; } Config;
typedef struct { unsigned session; long stamp; int enabled, held; char message[128]; } Status;
long boot_time(void);
unsigned pending_start(void);
int request_start(void);
Config defaults(void);
bool valid(Config c);
int config_read(Config *c);
int config_edit(const char *cmd, int value, unsigned session);
int status_read(Status *s);
int status_write(Status s);
double monotime(void);
bool want_hold(bool held, double percent, Config c);
#endif
