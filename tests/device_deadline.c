/* Exercise the exact bench wait on-device, without loading IOKit. */
#define main unused_bench_entry
#include "../experiments/lifecycle.c"
#undef main
int main(void){
    mach_timebase_info_data_t scale;
    mach_timebase_info(&scale);
    uint64_t start=mach_absolute_time();
    delay(90);
    double elapsed=(double)(mach_absolute_time()-start)*scale.numer/scale.denom/1e9;
    printf("Requested 90 s, elapsed %.3f s\n",elapsed);
    return elapsed<90 || elapsed>91;
}
