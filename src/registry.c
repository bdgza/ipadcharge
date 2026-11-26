/* Expose io_name_t in the legacy SDK device/device_types.h. */
#define IOKIT 1
#include "battery.h"
#include <mach/mach.h>
#include <device/device_types.h>
#include <stdio.h>
#include <sys/sysctl.h>

/* The 10.3 stub exports these routines but omits IOKitLib.h. The handles
 * below are mach_port_t (IOTypes.h); device_types.h supplies io_name_t. */
extern CFMutableDictionaryRef IOServiceMatching(const char *name);
extern mach_port_t IOServiceGetMatchingService(mach_port_t port, CFDictionaryRef match);
extern kern_return_t IORegistryEntryCreateCFProperties(mach_port_t entry,
    CFMutableDictionaryRef *properties, CFAllocatorRef allocator, UInt32 options);
extern kern_return_t IOObjectGetClass(mach_port_t object, io_name_t name);
extern kern_return_t IOObjectRelease(mach_port_t object);

static mach_port_t match_service(const char *class_name)
{
    CFMutableDictionaryRef match = IOServiceMatching(class_name);
    /* GetMatchingService consumes the matching dictionary. */
    return match ? IOServiceGetMatchingService(MACH_PORT_NULL, match) : MACH_PORT_NULL;
}

int registry_has_service(const char *class_name)
{
    mach_port_t service = match_service(class_name);
    if (!service) return 0;
    IOObjectRelease(service);
    return 1;
}

int read_registry(RegistrySample *sample)
{
    mach_port_t service = match_service("AppleARMPMUCharger");
    if (service == MACH_PORT_NULL) {
        fputs("AppleARMPMUCharger service unavailable\n", stderr);
        return 1;
    }

    sample->properties = NULL;
    sample->service_class[0] = '\0';
    io_name_t name;
    if (IOObjectGetClass(service, name) == KERN_SUCCESS)
        snprintf(sample->service_class, sizeof(sample->service_class), "%s", name);
    kern_return_t result = IORegistryEntryCreateCFProperties(service, &sample->properties,
                                                              kCFAllocatorDefault, 0);
    IOObjectRelease(service);
    if (result != KERN_SUCCESS || !sample->properties) {
        fprintf(stderr, "Cannot read charger properties (IOKit 0x%08x)\n", (unsigned)result);
        if (sample->properties) CFRelease(sample->properties);
        return 1;
    }
    size_t length = sizeof(sample->model);
    if (sysctlbyname("hw.machine", sample->model, &length, NULL, 0) != 0)
        sample->model[0] = '\0';
    sample->read_time = time(NULL);
    read_power_sources(sample);
    return 0;
}
