/* Simulate delayed wakeups without creating a power assertion. */
#include <mach/mach_time.h>
#include <unistd.h>
static uint64_t ticks;
static int fake_rate(mach_timebase_info_t r){r->numer=1;r->denom=1;return 0;}
static uint64_t clock_ticks(void){return ticks;}
static int late_sleep(useconds_t requested){
    ticks+=(uint64_t)requested*1000+80000000;
    return 0;
}
#define mach_absolute_time clock_ticks
#define mach_timebase_info fake_rate
#define usleep late_sleep
#define main bench_main
#include "../experiments/lifecycle.c"
#undef main
int main(void){
    delay(90);
    return ticks<90000000000ULL || ticks>90081000000ULL;
}
