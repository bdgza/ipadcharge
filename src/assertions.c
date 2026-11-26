#include "assertions.h"
#include "battery.h"
#include <dlfcn.h>
#include <mach/kern_return.h>
#include <stdio.h>

/* IOPMLib.h declares IOReturn IOPMCopyAssertionsStatus(CFDictionaryRef *).
 * IOReturn is kern_return_t. This is the only assertion function we call. */
typedef kern_return_t (*CopyStatus)(CFDictionaryRef *);

static CFDictionaryRef copy_status(void)
{
    CopyStatus copy = (CopyStatus)dlsym(RTLD_DEFAULT, "IOPMCopyAssertionsStatus");
    if (!copy) {
        fputs("IOPMCopyAssertionsStatus symbol unavailable\n", stderr);
        return NULL;
    }
    CFDictionaryRef status = NULL;
    kern_return_t result = copy(&status);
    if (result != KERN_SUCCESS) {
        fprintf(stderr, "Assertion status query failed (IOKit 0x%08x)\n", (unsigned)result);
        return NULL;
    }
    if (!status || CFGetTypeID(status) != CFDictionaryGetTypeID()) {
        if (status) CFRelease(status);
        fputs("Assertion status query returned no dictionary\n", stderr);
        return NULL;
    }
    return status;
}

static void show_level(const void *key, const void *value, void *context)
{
    (void)context;
    char name[256];
    int level;
    if (CFGetTypeID(key) != CFStringGetTypeID() ||
        !CFStringGetCString(key, name, sizeof(name), kCFStringEncodingUTF8)) {
        puts("(unreadable assertion type)");
        return;
    }
    if (CFGetTypeID(value) == CFNumberGetTypeID() &&
        CFNumberGetValue(value, kCFNumberIntType, &level))
        printf("%s  %d\n", name, level);
    else
        printf("%s  level unavailable\n", name);
}

int show_assertions(void)
{
    CFDictionaryRef status = copy_status();
    if (!status) return 1;
    printf("System-wide assertion levels (%ld types)\n", (long)CFDictionaryGetCount(status));
    CFDictionaryApplyFunction(status, show_level, NULL);
    CFRelease(status);
    return 0;
}

int show_probe(void)
{
    const char *classes[] = { "AppleARMPMUCharger", "IOPMPowerSource" };
    for (size_t i = 0; i < sizeof(classes) / sizeof(classes[0]); i++)
        printf("%s  service %s\n", classes[i], registry_has_service(classes[i]) ? "available" : "unavailable");
    const char *symbols[] = { "IOPMCopyAssertionsStatus", "IOPMAssertionCreateWithName",
                              "IOPMAssertionRelease", "IOPSGetPercentRemaining",
                              "IOPSCopyPowerSourcesInfo", "IOPSCopyPowerSourcesList",
                              "IOPSGetPowerSourceDescription" };
    for (size_t i = 0; i < sizeof(symbols) / sizeof(symbols[0]); i++)
        printf("%s  symbol %s\n", symbols[i], dlsym(RTLD_DEFAULT, symbols[i]) ? "available" : "unavailable");
    CFDictionaryRef status = copy_status();
    if (status) {
        CFStringRef types[] = { CFSTR("ChargeInhibit"), CFSTR("DisableInflow") };
        const char *names[] = { "ChargeInhibit", "DisableInflow" };
        for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++)
            printf("%s  %s\n", names[i], CFDictionaryContainsKey(status, types[i])
                   ? "identifier recognized by status query" : "identifier absent from status query");
    }
    puts("Functional hardware support for ChargeInhibit and DisableInflow: unknown");
    if (!status) return 1;
    CFRelease(status);
    return 0;
}
