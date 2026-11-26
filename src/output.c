#include "battery.h"
#include <math.h>
#include <stdio.h>

static void numeric(const char *label, double value, const char *format)
{
    printf("%-27s", label);
    if (isfinite(value)) printf(format, value);
    else fputs("Unavailable", stdout);
    putchar('\n');
}

static const char *yes_no(ReadingFlag value)
{
    if (value == UNKNOWN) return "Unavailable";
    return value == READING_YES ? "Yes" : "No";
}

static void line(const char *label, const char *value)
{
    printf("%-27s%s\n", label, value && *value ? value : "Unavailable");
}

static double read_time(const RegistrySample *s)
{
    return s->read_time == (time_t)-1 ? NAN : (double)s->read_time;
}

static double driver_age(const RegistrySample *s, const Battery *b)
{
    double age = read_time(s) - b->update_time;
    return age >= 0 ? age : NAN;
}

void show_status(const RegistrySample *s, const Battery *b)
{
    puts("iPadCharge " IPADCHARGE_VERSION);
    numeric("Battery display charge", b->display_percent, "%.1f%%");
    line("Display source", b->display_source);
    numeric("Raw charge trend", b->raw_percent, "%.3f%%");
    numeric("Read time (Unix seconds)", read_time(s), "%.0f");
    numeric("Driver UpdateTime (raw)", b->update_time, "%.0f");
    numeric("Driver snapshot age", driver_age(s, b), "%.0f s");
    line("Driver snapshot sequence", b->snapshot_sequence);
    numeric("Legacy nested SoC", b->explicit_soc, "%.0f%%");
    numeric("Reported capacity ratio", b->reported_percent, "%.3f%%");
    numeric("AbsoluteCapacity (raw)", b->absolute_capacity, "%.0f");
    numeric("IOPS percent remaining", s->iops_remaining, "%.0f%%");
    numeric("IOPS internal source", s->iops_description, "%.3f%%");
    numeric("IOPS minus reported", s->iops_remaining - b->reported_percent, "%+.3f pp");
    numeric("Display minus raw", b->display_percent - b->raw_percent, "%+.3f pp");
    numeric("Battery health (estimate)", b->health, "%.1f%%");
    numeric("Battery temperature", b->temperature, "%.2f °C");
    numeric("Battery voltage", b->voltage_mv / 1000, "%.3f V");
    numeric("Instant battery current", b->current_ma, "%+.0f mA");
    line("Charging", yes_no(b->charging));
    line("External power connected", yes_no(b->external));
    line("External charge capable", yes_no(b->capable));
    line("Fully charged", yes_no(b->full));
}

void show_info(const RegistrySample *s, const Battery *b)
{
    puts("iPadCharge " IPADCHARGE_VERSION);
    line("IORegistry class", s->service_class);
    line("Device model", s->model);
    line("Driver bundle identifier", b->driver_id);
    numeric("Design capacity", b->design, "%.0f mAh");
    numeric("Reported max capacity", b->max_capacity, "%.0f mAh");
    numeric("Raw max capacity", b->raw_max, "%.0f mAh");
    numeric("Reported current capacity", b->current_capacity, "%.0f mAh");
    numeric("Raw current capacity", b->raw_current, "%.0f mAh");
    numeric("Battery health (estimate)", b->health, "%.1f%%");
    numeric("Cycle count", b->cycles, "%.0f");
    numeric("Charge rate limit index", b->rate_index, "%.0f");
    numeric("Charger configuration", b->charger_config, "%.0f");
    numeric("Adapter power rating", b->adapter_watts, "%.0f W");
    numeric("Adapter voltage rating", b->adapter_mv, "%.0f mV");
    numeric("Adapter current rating", b->adapter_ma, "%.0f mA");
}

/* All column names, the schema version and charge_source are controlled by
 * this program. Registry strings never enter these machine formats. */
typedef struct {
    const char *name;
    double value;
} NumberField;

static void machine_sample(const RegistrySample *s, const Battery *b, bool csv, bool header)
{
    const NumberField numbers[] = {
        { "read_time_unix_s", read_time(s) },
        { "driver_update_time_raw", b->update_time },
        { "driver_snapshot_age_s", driver_age(s, b) },
        { "battery_data_soc_percent", b->explicit_soc },
        { "raw_capacity_percent", b->raw_percent },
        { "reported_capacity_percent", b->reported_percent },
        { "absolute_capacity_raw", b->absolute_capacity },
        { "raw_current_capacity_mah", b->raw_current },
        { "raw_max_capacity_mah", b->raw_max },
        { "current_capacity_mah", b->current_capacity },
        { "max_capacity_mah", b->max_capacity },
        { "iops_remaining_percent", s->iops_remaining },
        { "iops_internal_percent", s->iops_description },
        { "charge_percent", b->display_percent },
        { "iops_return_code", s->iops_return_code },
        { "iops_minus_reported_pp", s->iops_remaining - b->reported_percent },
        { "display_minus_raw_pp", b->display_percent - b->raw_percent },
        { "health_percent", b->health },
        { "temperature_c", b->temperature },
        { "voltage_mv", b->voltage_mv },
        { "instant_current_ma", b->current_ma }
    };
    const struct { const char *name; ReadingFlag value; } flags[] = {
        { "is_charging", b->charging }, { "external_connected", b->external },
        { "external_charge_capable", b->capable }, { "fully_charged", b->full }
    };
    size_t number_count = sizeof(numbers) / sizeof(numbers[0]);
    size_t flag_count = sizeof(flags) / sizeof(flags[0]);
    if (header) {
        fputs("schema_version", stdout);
        for (size_t i = 0; i < number_count; i++) printf(",%s", numbers[i].name);
        for (size_t i = 0; i < flag_count; i++) printf(",%s", flags[i].name);
        puts(",snapshot_sequence,charge_source");
    }

    fputs(csv ? "2" : "{\"schema_version\":2", stdout);
    for (size_t i = 0; i < number_count; i++) {
        putchar(',');
        if (!csv) printf("\"%s\":", numbers[i].name);
        if (isfinite(numbers[i].value)) printf("%.10g", numbers[i].value);
        else if (!csv) fputs("null", stdout);
    }
    for (size_t i = 0; i < flag_count; i++) {
        putchar(',');
        if (!csv) printf("\"%s\":", flags[i].name);
        if (flags[i].value != UNKNOWN) fputs(flags[i].value == READING_YES ? "true" : "false", stdout);
        else if (!csv) fputs("null", stdout);
    }
    if (csv) printf(",%s,%s\n", b->snapshot_sequence, b->display_source ? b->display_source : "");
    else {
        printf(",\"snapshot_sequence\":\"%s\",\"charge_source\":", b->snapshot_sequence);
        if (b->display_source) printf("\"%s\"", b->display_source);
        else fputs("null", stdout);
        puts("}");
    }
}

void show_json(const RegistrySample *s, const Battery *b)
{
    machine_sample(s, b, false, false);
}

void show_csv(const RegistrySample *s, const Battery *b, bool header)
{
    machine_sample(s, b, true, header);
}
