/* Separate, supervised bench executable. See RESEARCH.md before deployment.
 * Each build has one fixed assertion type and a powerd release deadline. */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <mach/mach_time.h>
#include <math.h>
#include <mach/kern_return.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

typedef kern_return_t (*Create)(CFStringRef, CFStringRef, CFStringRef, CFStringRef,
                                CFStringRef, CFTimeInterval, CFStringRef, uint32_t *);
typedef kern_return_t (*Release)(uint32_t);
typedef kern_return_t (*CopyByPID)(CFDictionaryRef *);
#ifdef IPADCHARGE_FEASIBILITY
#define ASSERTION_TYPE CFSTR("ChargeInhibit")
#define TRIAL_NAME CFSTR("ipadcharge.feasibility.%d.%ld")
enum { timeout_seconds = 120, hold_seconds = 90 };
#else
#define ASSERTION_TYPE CFSTR("PreventUserIdleSystemSleep")
#define TRIAL_NAME CFSTR("ipadcharge.lifecycle.%d.%ld")
enum { timeout_seconds = 30, hold_seconds = 12 };
#endif

static volatile sig_atomic_t interrupted;

static void stop(int sig)
{
    interrupted = sig;
}

static void delay(unsigned seconds)
{
    mach_timebase_info_data_t rate;
    mach_timebase_info(&rate);
    double seconds_per_tick=(double)rate.numer/rate.denom/1e9;
    uint64_t start=mach_absolute_time();
    while(!interrupted){
        double left=seconds-(mach_absolute_time()-start)*seconds_per_tick;
        if(left<=0)break;
        usleep((useconds_t)(fmin(left,0.25)*1e6));
    }
}

static CFStringRef trial_name(int pid, long started)
{
    return CFStringCreateWithFormat(NULL, NULL, TRIAL_NAME, pid, started);
}

/* The output is meaningful only after the same observer sees the trial present.
 * Unknown or malformed results must never count as evidence of cleanup. */
typedef enum { UNKNOWN, ABSENT, ACTIVE, INACTIVE } Observation;

static int observe(void *kit, int pid, long started)
{
    CopyByPID copy = (CopyByPID)dlsym(kit, "IOPMCopyAssertionsByProcess");
    if (!copy) return 1;
    CFDictionaryRef by_pid = NULL;
    kern_return_t kr = copy(&by_pid);
    printf("time=%ld query=0x%08x ", (long)time(NULL), (unsigned)kr);
    if (kr != KERN_SUCCESS || !by_pid) {
        puts("unavailable");
        return 1;
    }
    CFNumberRef key = CFNumberCreate(NULL, kCFNumberIntType, &pid);
    CFStringRef name = trial_name(pid, started);
    Observation state = UNKNOWN;
    if (key && name && CFGetTypeID(by_pid) == CFDictionaryGetTypeID()) {
        CFArrayRef entries = CFDictionaryGetValue(by_pid, key);
        if (!entries) state = ABSENT;
        else if (CFGetTypeID(entries) == CFArrayGetTypeID()) {
            state = ABSENT;
            for (CFIndex i = 0; i < CFArrayGetCount(entries); ++i) {
                CFTypeRef entry = CFArrayGetValueAtIndex(entries, i);
                if (CFGetTypeID(entry) != CFDictionaryGetTypeID()) { state = UNKNOWN; continue; }
                CFTypeRef label = CFDictionaryGetValue(entry, CFSTR("AssertName"));
                if (!label || CFGetTypeID(label) != CFStringGetTypeID()) { state = UNKNOWN; continue; }
                if (!CFEqual(label, name)) continue;
                CFTypeRef type = CFDictionaryGetValue(entry, CFSTR("AssertType"));
                CFNumberRef level = CFDictionaryGetValue(entry, CFSTR("AssertLevel"));
                int value;
                state = UNKNOWN;
                if (type && CFEqual(type, ASSERTION_TYPE) && level &&
                    CFGetTypeID(level) == CFNumberGetTypeID() && CFNumberGetValue(level, kCFNumberIntType, &value)) {
                    printf("level=%d ", value);
                    state = value ? ACTIVE : INACTIVE;
                }
                break;
            }
        }
    }
    const char *labels[] = {"unknown", "absent", "active", "inactive"};
    puts(labels[state]);
    if (name) CFRelease(name);
    if (key) CFRelease(key);
    CFRelease(by_pid);
    return state == UNKNOWN;
}

static int owner(void *kit, bool early_release)
{
    Create create = (Create)dlsym(kit, "IOPMAssertionCreateWithDescription");
    Release release = (Release)dlsym(kit, "IOPMAssertionRelease");
    if (!create || !release || !dlsym(kit, "IOPMCopyAssertionsByProcess")) return 1;
    struct sigaction action = {0};
    action.sa_handler = stop;
    sigemptyset(&action.sa_mask);
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) return 1;
    if (sigaction(SIGTERM, &action, NULL) || sigaction(SIGINT, &action, NULL) ||
        sigaction(SIGHUP, &action, NULL)) return 1;
    int pid = getpid();
    long started = (long)time(NULL);
    CFStringRef name = trial_name(pid, started);
    if (!name) return 1;
    printf("observer arguments: -o %d %ld\n", pid, started);
    delay(5); /* Give the second process a pre-creation observation. */
    uint32_t id = 0;
    if (interrupted) { CFRelease(name); return 1; }
    kern_return_t kr = create(ASSERTION_TYPE, name, NULL, NULL,
                              NULL, timeout_seconds, CFSTR("TimeoutActionRelease"), &id);
    CFRelease(name);
    printf("time=%ld create=0x%08x id=%u\n", (long)time(NULL), (unsigned)kr, (unsigned)id);
    if (kr != KERN_SUCCESS) return 1;
    delay(early_release ? hold_seconds : 45);
    /* The expiry trial leaves a 15-second observation window before this
     * fallback. Release can legitimately fail if powerd already removed it. */
    kr = release(id);
    printf("time=%ld release=0x%08x signal=%d\n", (long)time(NULL), (unsigned)kr, (int)interrupted);
    delay(8); /* Distinguish explicit release from cleanup on process exit. */
    return (early_release || interrupted) && kr != KERN_SUCCESS;
}

static long positive(const char *text)
{
    char *end;
    errno = 0;
    long n = strtol(text, &end, 10);
    return !errno && !*end && n > 0 ? n : 0;
}

int main(int argc, char **argv)
{
    bool single_option = argc >= 2 && argv[1][0] == '-' && argv[1][1] && !argv[1][2];
    bool observe_mode = single_option && argv[1][1] == 'o' && argc == 4;
    bool owner_mode = single_option && (argv[1][1] == 'r' || argv[1][1] == 't') && argc == 2;
#ifdef IPADCHARGE_FEASIBILITY
    owner_mode = owner_mode && argv[1][1] == 'r';
#endif
    long pid = observe_mode ? positive(argv[2]) : 0;
    long started = observe_mode ? positive(argv[3]) : 0;
    if (!owner_mode && !(observe_mode && pid && pid <= INT_MAX && started)) {
#ifdef IPADCHARGE_FEASIBILITY
        fputs("Usage: feasibility -o PID START | -r\n", stderr);
#else
        fputs("Usage: lifecycle -o PID START | -r | -t\n", stderr);
#endif
        return 2;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    void *kit = dlopen("/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit", RTLD_LAZY);
    if (!kit) return 1;
    int result = observe_mode ? observe(kit, (int)pid, started) : owner(kit, argv[1][1] == 'r');
    dlclose(kit);
    return result;
}
