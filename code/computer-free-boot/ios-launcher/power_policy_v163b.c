#include "power_policy.h"

#include <stddef.h>

static void clear_bytes(void *pointer, size_t bytes)
{
    uint8_t *output = pointer;
    size_t index;
    if (pointer == 0) return;
    for (index = 0; index < bytes; ++index) output[index] = 0;
}

static void set_error(char *output, uint32_t capacity, const char *message)
{
    uint32_t index = 0;
    if (output == 0 || capacity == 0) return;
    while (message[index] != 0 && index + 1U < capacity) {
        output[index] = message[index];
        ++index;
    }
    output[index] = 0;
}

int bo_validate_power_policy(const struct bo_power_sample *sample,
    struct bo_power_decision *decision, char *error, uint32_t error_bytes)
{
    uint64_t scaled;
    uint32_t percent;
    clear_bytes(decision, decision == 0 ? 0 : sizeof(*decision));
    set_error(error, error_bytes, "invalid power-policy arguments");
    if (sample == 0 || decision == 0) return -1;
    if (sample->sample_age_ms > BO_POWER_MAX_SAMPLE_AGE_MS) {
        set_error(error, error_bytes, "power sample is stale");
        return -1;
    }
    if (sample->battery_installed != 1U || sample->external_connected > 1U) {
        set_error(error, error_bytes, "battery is unavailable");
        return -1;
    }
    if (sample->maximum_capacity == 0 ||
        sample->maximum_capacity > 100000U ||
        sample->current_capacity > sample->maximum_capacity ||
        sample->current_capacity > UINT64_MAX / 100U) {
        set_error(error, error_bytes, "battery capacity is invalid");
        return -1;
    }
    scaled = sample->current_capacity * 100U;
    percent = (uint32_t)(scaled / sample->maximum_capacity);
    if (percent < BO_POWER_MIN_PERCENT) {
        set_error(error, error_bytes, "battery is below boot minimum");
        return -1;
    }
    if (sample->temperature_millic < BO_POWER_MIN_MILLIC ||
        sample->temperature_millic > BO_POWER_MAX_MILLIC) {
        set_error(error, error_bytes, "battery temperature is outside boot range");
        return -1;
    }
    decision->battery_percent = percent;
    decision->externally_powered = sample->external_connected;
    decision->temperature_millic = (int32_t)sample->temperature_millic;
    set_error(error, error_bytes, "power policy accepted");
    return 0;
}
