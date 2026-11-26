#include "battery.h"
#include <dlfcn.h>
#include <mach/kern_return.h>
#include <math.h>

/* Optional entry points from IOPowerSources{,Private}.h. A failed direct
 * query can return 100 in the output parameter, so always check its result. */
void read_power_sources(RegistrySample *sample)
{
    kern_return_t (*remaining)(int *, bool *, bool *) = dlsym(RTLD_DEFAULT, "IOPSGetPercentRemaining");
    CFTypeRef (*copy_info)(void) = dlsym(RTLD_DEFAULT, "IOPSCopyPowerSourcesInfo");
    CFArrayRef (*copy_list)(CFTypeRef) = dlsym(RTLD_DEFAULT, "IOPSCopyPowerSourcesList");
    CFDictionaryRef (*describe)(CFTypeRef, CFTypeRef) = dlsym(RTLD_DEFAULT, "IOPSGetPowerSourceDescription");
    sample->iops_remaining = NAN;
    sample->iops_description = NAN;
    sample->iops_return_code = NAN;
    int value = -1;
    if (remaining) {
        kern_return_t result = remaining(&value, NULL, NULL);
        sample->iops_return_code = (uint32_t)result;
        if (result == KERN_SUCCESS && value >= 0 && value <= 100)
            sample->iops_remaining = value;
    }
    if (!copy_info || !copy_list || !describe) return;
    CFTypeRef info = copy_info();
    if (!info) return;
    CFArrayRef list = copy_list(info);
    if (list && CFGetTypeID(list) == CFArrayGetTypeID()) {
        for (CFIndex i = 0; i < CFArrayGetCount(list); i++) {
            CFTypeRef source = CFArrayGetValueAtIndex(list, i);
            sample->iops_description = internal_source_percent(describe(info, source));
            if (isfinite(sample->iops_description)) break;
        }
    }
    if (list) CFRelease(list);
    CFRelease(info);
}
