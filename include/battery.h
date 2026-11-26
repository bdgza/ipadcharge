#ifndef IPADCHARGE_BATTERY_H
#define IPADCHARGE_BATTERY_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <time.h>

#define IPADCHARGE_VERSION "0.3.0"

typedef struct {
    CFMutableDictionaryRef properties; /* Owned by the caller on success. */
    char service_class[128];
    char model[128];
    time_t read_time;
    double iops_remaining, iops_description, iops_return_code;
} RegistrySample;

typedef enum { UNKNOWN = -1, READING_NO = 0, READING_YES = 1 } ReadingFlag;

typedef struct {
    /* NAN means unavailable. Capacity sets stay paired with their own maximum. */
    double display_percent, health, temperature, voltage_mv, current_ma;
    double current_capacity, max_capacity, raw_current, raw_max, design, cycles;
    double rate_index, charger_config, adapter_watts, adapter_mv, adapter_ma;
    double update_time, explicit_soc, raw_percent, reported_percent, absolute_capacity;
    const char *display_source;
    const char *snapshot_sequence;
    ReadingFlag charging, external, capable, full;
    char driver_id[256];
} Battery;

void read_power_sources(RegistrySample *sample);
double internal_source_percent(CFDictionaryRef description);
int registry_has_service(const char *class_name);
int read_registry(RegistrySample *sample);
void decode_battery(const RegistrySample *sample, Battery *battery, double *last_update);
void show_status(const RegistrySample *sample, const Battery *battery);
void show_json(const RegistrySample *sample, const Battery *battery);
void show_csv(const RegistrySample *sample, const Battery *battery, bool header);
void show_info(const RegistrySample *sample, const Battery *battery);

#endif
