#include "battery.h"
#include <math.h>

static CFTypeRef property(CFDictionaryRef dict, CFStringRef key, CFTypeID type)
{
    CFTypeRef value = dict ? CFDictionaryGetValue(dict, key) : NULL;
    return value && CFGetTypeID(value) == type ? value : NULL;
}

static double integer(CFDictionaryRef dict, CFStringRef key)
{
    CFNumberRef value = property(dict, key, CFNumberGetTypeID());
    int64_t result;
    if (!value || CFNumberIsFloatType(value) ||
        !CFNumberGetValue(value, kCFNumberSInt64Type, &result))
        return NAN;
    /* All supported counters and physical quantities fit exactly here. */
    return result >= INT32_MIN && result <= (int64_t)UINT32_MAX ? (double)result : NAN;
}

static double between(double value, double low, double high)
{
    return value >= low && value <= high ? value : NAN;
}

static double capacity(CFDictionaryRef dict, CFStringRef key, double minimum)
{
    /* Exclude sentinel values and numbers outside this single-pack iPad's range. */
    return between(integer(dict, key), minimum, 100000);
}

static ReadingFlag flag(CFDictionaryRef dict, CFStringRef key)
{
    CFBooleanRef boolean = property(dict, key, CFBooleanGetTypeID());
    if (boolean) return CFBooleanGetValue(boolean) ? READING_YES : READING_NO;
    double value = integer(dict, key);
    if (value == 0) return READING_NO;
    if (value == 1) return READING_YES;
    return UNKNOWN;
}

static double percent(double current, double maximum)
{
    return maximum > 0 ? between(100 * current / maximum, 0, 100) : NAN;
}

double internal_source_percent(CFDictionaryRef description)
{
    if (!description || CFGetTypeID(description) != CFDictionaryGetTypeID()) return NAN;
    CFTypeRef type = CFDictionaryGetValue(description, CFSTR("Type"));
    CFTypeRef transport = CFDictionaryGetValue(description, CFSTR("Transport Type"));
    if (type ? !CFEqual(type, CFSTR("InternalBattery"))
             : !transport || !CFEqual(transport, CFSTR("Internal")))
        return NAN;
    if (CFDictionaryContainsKey(description, CFSTR("Is Present")) &&
        flag(description, CFSTR("Is Present")) != READING_YES) return NAN;
    return percent(integer(description, CFSTR("Current Capacity")),
                   integer(description, CFSTR("Max Capacity")));
}

static const char *snapshot_sequence(double update, time_t sample_time, double *last_update)
{
    if (sample_time != (time_t)-1 && update > (double)sample_time) {
        if (last_update) *last_update = NAN;
        return "future";
    }
    if (!last_update) return isfinite(update) ? "single" : "unknown";
    double previous = *last_update;
    *last_update = update;
    if (!isfinite(update)) return "unknown";
    if (!isfinite(previous)) return "first";
    if (update < previous) return "regressed";
    return update == previous ? "repeated" : "advanced";
}

void decode_battery(const RegistrySample *sample, Battery *b, double *last_update)
{
    CFDictionaryRef props = sample->properties;
    CFDictionaryRef data = property(props, CFSTR("BatteryData"), CFDictionaryGetTypeID());
    CFDictionaryRef adapter = property(props, CFSTR("AdapterDetails"), CFDictionaryGetTypeID());
    b->design = capacity(props, CFSTR("DesignCapacity"), 1);
    b->max_capacity = capacity(props, CFSTR("MaxCapacity"), 1);
    b->raw_max = capacity(props, CFSTR("AppleRawMaxCapacity"), 1);
    b->current_capacity = capacity(props, CFSTR("CurrentCapacity"), 0);
    b->raw_current = capacity(props, CFSTR("AppleRawCurrentCapacity"), 0);
    b->health = 100 * b->max_capacity / b->design;
    b->absolute_capacity = capacity(props, CFSTR("AbsoluteCapacity"), 0);
    b->explicit_soc = between(integer(data, CFSTR("StateOfCharge")), 0, 100);
    b->raw_percent = percent(b->raw_current, b->raw_max);
    b->reported_percent = percent(b->current_capacity, b->max_capacity);
    b->display_percent = sample->iops_remaining;
    b->display_source = "IOPSGetPercentRemaining";
    if (!isfinite(b->display_percent)) {
        b->display_percent = b->reported_percent;
        b->display_source = isfinite(b->reported_percent) ? "reported_capacity_ratio" : NULL;
    }

    b->temperature = between(integer(props, CFSTR("Temperature")), -5000, 12000) / 100;
    b->voltage_mv = between(integer(props, CFSTR("Voltage")), 1, 10000);
    double current = integer(props, CFSTR("InstantAmperage"));
    if (current >= 2147483648.0) current -= 4294967296.0;
    b->current_ma = between(current, -20000, 20000);
    b->charging = flag(props, CFSTR("IsCharging"));
    b->external = flag(props, CFSTR("ExternalConnected"));
    b->capable = flag(props, CFSTR("ExternalChargeCapable"));
    b->full = flag(props, CFSTR("FullyCharged"));
    b->cycles = between(integer(props, CFSTR("CycleCount")), 0, INT32_MAX);
    b->rate_index = between(integer(props, CFSTR("AppleChargeRateLimitIndex")), 0, INT32_MAX);
    b->charger_config = between(integer(props, CFSTR("ChargerConfiguration")), 0, INT32_MAX);
    b->adapter_watts = between(integer(adapter, CFSTR("Watts")), 0, 1000);
    b->adapter_mv = between(integer(adapter, CFSTR("Voltage")), 0, 50000);
    b->adapter_ma = between(integer(adapter, CFSTR("Current")), 0, 20000);
    b->update_time = between(integer(props, CFSTR("UpdateTime")), 1, INT32_MAX);
    b->snapshot_sequence = snapshot_sequence(b->update_time, sample->read_time, last_update);
    CFStringRef id = property(props, CFSTR("CFBundleIdentifier"), CFStringGetTypeID());
    if (!id || !CFStringGetCString(id, b->driver_id, sizeof(b->driver_id), kCFStringEncodingUTF8))
        b->driver_id[0] = '\0';
}
