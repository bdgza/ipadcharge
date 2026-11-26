#include "battery.h"
#include <stdio.h>
#include <mach/kern_return.h>
#include <stdlib.h>
#include <string.h>

/* Export the same query ABI for dlsym so fixtures exercise the production
 * query path, including an API error that writes 100 into its out parameter. */
static CFDictionaryRef power_fixture;

kern_return_t IOPSGetPercentRemaining(int *value, bool *charging, bool *full)
{
    (void)charging;
    (void)full;
    *value = 100;
    CFTypeRef n = CFDictionaryGetValue(power_fixture, CFSTR("FixtureRemaining"));
    if (!n || CFGetTypeID(n) != CFNumberGetTypeID()) return KERN_FAILURE;
    return CFNumberGetValue(n, kCFNumberIntType, value) ? KERN_SUCCESS : KERN_FAILURE;
}

CFTypeRef IOPSCopyPowerSourcesInfo(void)
{
    return CFRetain(power_fixture);
}

CFArrayRef IOPSCopyPowerSourcesList(CFTypeRef info)
{
    CFTypeRef source = CFDictionaryGetValue(info, CFSTR("FixtureIOPS"));
    return CFArrayCreate(NULL, &source, source ? 1 : 0, &kCFTypeArrayCallBacks);
}

CFDictionaryRef IOPSGetPowerSourceDescription(CFTypeRef info, CFTypeRef source)
{
    (void)info;
    return source;
}

/* This adapter is linked only into the macOS test executable. */
int read_registry(RegistrySample *sample)
{
    const char *path = getenv("IPADCHARGE_FIXTURE");
    if (!path) return 1;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path,
                                                          (CFIndex)strlen(path), false);
    if (!url) return 1;
    CFReadStreamRef stream = CFReadStreamCreateWithFile(NULL, url);
    CFRelease(url);
    if (!stream) return 1;
    CFPropertyListRef plist = NULL;
    if (CFReadStreamOpen(stream)) {
        plist = CFPropertyListCreateWithStream(NULL, stream, 0,
                    kCFPropertyListMutableContainers, NULL, NULL);
        CFReadStreamClose(stream);
    }
    CFRelease(stream);
    if (!plist || CFGetTypeID(plist) != CFDictionaryGetTypeID()) {
        if (plist) CFRelease(plist);
        fputs("Cannot read fixture dictionary\n", stderr);
        return 1;
    }
    sample->properties = (CFMutableDictionaryRef)plist;
    strcpy(sample->service_class, "AppleARMPMUCharger");
    strcpy(sample->model, "iPad3,5");
    sample->read_time = 1700000000;
    power_fixture = sample->properties;
    read_power_sources(sample);
    power_fixture = NULL;
    return 0;
}

int registry_has_service(const char *class_name)
{
    return strcmp(class_name, "AppleARMPMUCharger") == 0 || strcmp(class_name, "IOPMPowerSource") == 0;
}
