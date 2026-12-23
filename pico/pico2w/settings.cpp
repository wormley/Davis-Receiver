#include "pico2w/settings.h"

#include <stdio.h>
#include <string.h>
#include "hardware/flash.h"
#include "pico/multicore.h"
#include "pico2w/config.h"
#include "lwip/ip_addr.h"

namespace {
constexpr uint32_t SETTINGS_MAGIC = 0x53565244; // "DAVS" in little endian
constexpr uint32_t SETTINGS_OFFSET = PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE;

struct SettingsHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t payload_size;
    uint32_t crc;
};
struct SettingsRecord {
    SettingsHeader header;
    DavisSettings settings;
};
static_assert(sizeof(SettingsRecord) <= FLASH_SECTOR_SIZE, "settings record exceeds flash sector");

DavisSettings current_settings;
DavisWifiCredential credentials[3];
size_t credential_count = 0;

void copy_string(char *destination, size_t capacity, const char *source) {
    if (capacity == 0) return;
    snprintf(destination, capacity, "%s", source == nullptr ? "" : source);
}

DavisSettings defaults() {
    DavisSettings settings = {};
    for (size_t i = 0; i < 3; ++i) {
        copy_string(settings.ssid[i], sizeof(settings.ssid[i]), davis_wifi_credential_slots[i].ssid);
        copy_string(settings.psk[i], sizeof(settings.psk[i]), davis_wifi_credential_slots[i].password);
        settings.open[i] = davis_wifi_credential_slots[i].open != 0;
    }
    copy_string(settings.weewx_address, sizeof(settings.weewx_address), DAVIS_WEEWX_ADDRESS);
    settings.weewx_port = DAVIS_WEEWX_PORT;
    settings.mqtt_enabled = DAVIS_MQTT_ENABLED;
    copy_string(settings.mqtt_host, sizeof(settings.mqtt_host), DAVIS_MQTT_HOST);
    settings.mqtt_port = DAVIS_MQTT_PORT;
    copy_string(settings.mqtt_client_id, sizeof(settings.mqtt_client_id), DAVIS_MQTT_CLIENT_ID);
    copy_string(settings.mqtt_username, sizeof(settings.mqtt_username), DAVIS_MQTT_USERNAME);
    copy_string(settings.mqtt_password, sizeof(settings.mqtt_password), DAVIS_MQTT_PASSWORD);
    copy_string(settings.mqtt_base_topic, sizeof(settings.mqtt_base_topic), DAVIS_MQTT_BASE_TOPIC);
    settings.mqtt_keepalive = DAVIS_MQTT_KEEPALIVE;
    settings.mqtt_retry_ms = DAVIS_MQTT_RETRY_MS;
    settings.bme_enabled = DAVIS_BME280_ENABLED;
    return settings;
}

void rebuild_credentials() {
    credential_count = 0;
    for (size_t i = 0; i < 3; ++i) {
        if (current_settings.ssid[i][0] == '\0') continue;
        credentials[credential_count].ssid = current_settings.ssid[i];
        credentials[credential_count].password = current_settings.psk[i];
        credentials[credential_count].open = current_settings.open[i];
        credential_count++;
    }
}

uint32_t crc32(const uint8_t *data, size_t length) {
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 1) ? (crc >> 1) ^ 0xedb88320u : crc >> 1;
    }
    return ~crc;
}

bool valid(const DavisSettings &settings) {
    for (size_t i = 0; i < 3; ++i) {
        if (strlen(settings.ssid[i]) > 32 || strlen(settings.psk[i]) > 64) return false;
    }
    ip_addr_t address;
    if (settings.weewx_address[0] == '\0' || !ipaddr_aton(settings.weewx_address, &address) ||
        settings.weewx_port == 0)
        return false;
    if (!settings.mqtt_enabled) return true;
    return settings.mqtt_host[0] != '\0' && settings.mqtt_client_id[0] != '\0' &&
           settings.mqtt_base_topic[0] != '\0' && settings.mqtt_port != 0 &&
           settings.mqtt_keepalive != 0 && settings.mqtt_retry_ms != 0;
}
}

const DavisSettings &davis_settings() {
    return current_settings;
}

size_t davis_wifi_credential_count(void) {
    return credential_count;
}

const DavisWifiCredential *davis_wifi_credential_at(size_t index) {
    return index < credential_count ? &credentials[index] : nullptr;
}

bool davis_settings_save(const DavisSettings &settings) {
    if (!valid(settings)) return false;
    SettingsRecord record = {};
    record.header.magic = SETTINGS_MAGIC;
    record.header.version = DAVIS_SETTINGS_VERSION;
    record.header.payload_size = sizeof(DavisSettings);
    record.header.crc = crc32(reinterpret_cast<const uint8_t *>(&settings), sizeof(settings));
    memcpy(&record.settings, &settings, sizeof(settings));

    // Program a complete erased sector so flash_page_aligned writes are
    // satisfied even though the actual record is much smaller.
    static uint8_t image[FLASH_SECTOR_SIZE];
    memset(image, 0xff, sizeof(image));
    memcpy(image, &record, sizeof(record));
    multicore_lockout_start_blocking();
    flash_range_erase(SETTINGS_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(SETTINGS_OFFSET, image, sizeof(image));
    multicore_lockout_end_blocking();
    current_settings = settings;
    rebuild_credentials();
    return true;
}

bool davis_settings_load() {
    current_settings = defaults();
    rebuild_credentials();
    SettingsRecord record = {};
    const uint8_t *flash = reinterpret_cast<const uint8_t *>(XIP_BASE + SETTINGS_OFFSET);
    memcpy(&record, flash, sizeof(record));
    const bool record_valid = record.header.magic == SETTINGS_MAGIC &&
        record.header.version == DAVIS_SETTINGS_VERSION &&
        record.header.payload_size == sizeof(DavisSettings) &&
        record.header.crc == crc32(reinterpret_cast<const uint8_t *>(&record.settings), sizeof(record.settings)) &&
        valid(record.settings);
    if (record_valid) current_settings = record.settings;
    rebuild_credentials();
    if (!record_valid) davis_settings_save(current_settings);
    return record_valid;
}
