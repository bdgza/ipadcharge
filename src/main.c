#include "assertions.h"
#include "battery.h"
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>

static const char usage[] =
    "Usage: ipadcharge --help | --version | status [--json] | info | assertions | probe | watch [--interval SECONDS] [--csv]\n"
    "Watch interval: 1 to 86400 seconds (default 30). Ctrl+C stops watching.\n";

typedef enum { STATUS, JSON, INFO, CSV } Output;

static int report(Output format, bool header, double *last_update)
{
    RegistrySample sample;
    Battery battery;
    if (read_registry(&sample)) return 1;
    decode_battery(&sample, &battery, last_update);
    CFRelease(sample.properties);
    switch (format) {
    case STATUS: show_status(&sample, &battery); break;
    case JSON: show_json(&sample, &battery); break;
    case CSV: show_csv(&sample, &battery, header); break;
    case INFO: show_info(&sample, &battery); break;
    }
    if (fflush(stdout) == EOF || ferror(stdout)) {
        fputs("Cannot write output\n", stderr);
        return 1;
    }
    return 0;
}

static volatile sig_atomic_t stopped;
static void stop_watch(int signo)
{
    (void)signo;
    stopped = 1;
}

static int watch(long seconds, Output format)
{
    struct sigaction action = {0};
    action.sa_handler = stop_watch;
    sigemptyset(&action.sa_mask);
    sigset_t signals, previous;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    if (sigaction(SIGINT, &action, NULL) || sigaction(SIGTERM, &action, NULL) ||
        sigprocmask(SIG_BLOCK, &signals, &previous)) {
        perror("watch signal setup");
        return 1;
    }
    sigset_t waiting = previous;
    sigdelset(&waiting, SIGINT);
    sigdelset(&waiting, SIGTERM);
    int result = 0;
    bool first = true;
    double last_update = NAN;
    while (!stopped) {
        result = report(format, first, &last_update);
        first = false;
        if (result || stopped) break;
        struct timespec delay = { .tv_sec = seconds };
        /* Unmask stop signals atomically with sleep, including signals received
         * while printing the sample. */
        if (pselect(0, NULL, NULL, NULL, &delay, &waiting) < 0 && errno != EINTR) {
            perror("watch sleep");
            result = 1;
            break;
        }
        if (!stopped && format == STATUS) putchar('\n');
    }
    sigprocmask(SIG_SETMASK, &previous, NULL);
    return result;
}

/* The 10.3 SDK stub lacks the public strcmp export. CLI words are ASCII. */
static int matches(const char *word, const char *option)
{
    while (*option && *word == *option) {
        word++;
        option++;
    }
    return *word == *option;
}

static int watch_command(int argc, char **argv)
{
    long interval = 0;
    Output format = STATUS;
    for (int i = 2; i < argc; i++) {
        if (matches(argv[i], "--csv") && format != CSV) {
            format = CSV;
            continue;
        }
        if (!matches(argv[i], "--interval") || interval || ++i >= argc)
            return 2;
        const char *value = argv[i];
        if (!*value || strspn(value, "0123456789") != strlen(value)) return 2;
        interval = strtol(value, NULL, 10);
        if (interval < 1 || interval > 86400) return 2;
    }
    return watch(interval ? interval : 30, format);
}

int main(int argc, char **argv)
{
    if (argc == 2 && matches(argv[1], "--help")) {
        fputs(usage, stdout);
        return 0;
    }
    if (argc == 2 && matches(argv[1], "--version")) {
        puts("iPadCharge " IPADCHARGE_VERSION);
        return 0;
    }
    if (argc == 2 && matches(argv[1], "probe")) return show_probe();
    if (argc == 2 && matches(argv[1], "assertions")) return show_assertions();
    if (argc == 2 && matches(argv[1], "info")) return report(INFO, false, NULL);
    if (argc == 2 && matches(argv[1], "status")) return report(STATUS, false, NULL);
    if (argc == 3 && matches(argv[1], "status") && matches(argv[2], "--json"))
        return report(JSON, false, NULL);
    if (argc >= 2 && matches(argv[1], "watch")) {
        int result = watch_command(argc, argv);
        if (result != 2) return result;
    }
    fputs(usage, stderr);
    return 2;
}
