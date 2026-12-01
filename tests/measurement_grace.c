#define main controller_entry
#include "../controller/main.c"
#undef main
#include <assert.h>
int main(void){
    RegistrySample r={.read_time=1000,.iops_remaining=65};
    Battery b={.external=READING_YES,.display_percent=65,.reported_percent=65,
        .update_time=980,.snapshot_sequence="repeated",.explicit_soc=8,
        .raw_current=8644,.raw_max=8442};
    assert(!measurement_rejection(&r,&b)); /* Repeated timestamp and revised raw estimate. */
    b.update_time=945;assert(!measurement_rejection(&r,&b));
    b.update_time=939;assert(measurement_rejection(&r,&b));
    b.update_time=1001;assert(measurement_rejection(&r,&b));
    b.update_time=980;b.display_percent=NAN;assert(measurement_rejection(&r,&b));
    b.display_percent=65;b.reported_percent=62;assert(measurement_rejection(&r,&b));
    b.reported_percent=65;b.snapshot_sequence="regressed";assert(measurement_rejection(&r,&b));
    b.snapshot_sequence="advanced";r.iops_remaining=NAN;assert(!measurement_rejection(&r,&b));
    assert(!monitoring_expired(599,0));assert(monitoring_expired(600,0));
}
