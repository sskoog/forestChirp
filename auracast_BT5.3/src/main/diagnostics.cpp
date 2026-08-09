#include "diagnostics.hpp"
#include "config.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "driver/temperature_sensor.h"

static const char* TAG = "DIAG_2HZ";

namespace Diagnostics {

static temperature_sensor_handle_t temp_handle = nullptr;

DiagnosticMonitor::DiagnosticMonitor(Bluetooth::BleAudioReceiver& ble_receiver, Audio::DspHighPassFilter& filter)
    : m_ble_receiver(ble_receiver), m_filter(filter) {}

DiagnosticMonitor::~DiagnosticMonitor() {
    stop();
}

esp_err_t DiagnosticMonitor::start() {
    // Initialize onboard ESP32-C6 Temperature Sensor
    temperature_sensor_config_t temp_cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 100);
    esp_err_t ret = temperature_sensor_install(&temp_cfg, &temp_handle);
    if (ret == ESP_OK) {
        temperature_sensor_enable(temp_handle);
    } else {
        ESP_LOGW(TAG, "Temperature sensor install failed: %s", esp_err_to_name(ret));
    }

    // Create 2 Hz (500 ms interval) FreeRTOS telemetry task
    BaseType_t task_ret = xTaskCreate(taskRoutine, "diag_2hz_task", DIAGNOSTICS_TASK_STACK_SIZE, this, DIAGNOSTICS_TASK_PRIORITY, &m_task_handle);
    if (task_ret == pdPASS) {
        m_is_running = true;
        ESP_LOGI(TAG, "2 Hz Diagnostic Telemetry Task Started (USB Virtual Serial Port).");
        return ESP_OK;
    }
    return ESP_FAIL;
}

void DiagnosticMonitor::stop() {
    if (m_is_running && m_task_handle) {
        vTaskDelete(m_task_handle);
        m_task_handle = nullptr;
        m_is_running = false;
    }
    if (temp_handle) {
        temperature_sensor_disable(temp_handle);
        temperature_sensor_uninstall(temp_handle);
        temp_handle = nullptr;
    }
}

void DiagnosticMonitor::taskRoutine(void* pvParameters) {
    auto* instance = static_cast<DiagnosticMonitor*>(pvParameters);
    TickType_t last_wake_time = xTaskGetTickCount();
    const TickType_t interval_ticks = pdMS_TO_TICKS(DIAGNOSTICS_TASK_INTERVAL_MS); // 2 Hz frequency

    while (instance->m_is_running) {
        instance->printDiagnostics();
        vTaskDelayUntil(&last_wake_time, interval_ticks);
    }
}

void DiagnosticMonitor::printDiagnostics() {
    m_loop_count++;

    // 1. Temperature Sensor Reading
    float cpu_temp_celsius = 0.0f;
    if (temp_handle) {
        temperature_sensor_get_celsius(temp_handle, &cpu_temp_celsius);
    }

    // 2. Memory & Heap Utilization
    uint32_t free_heap = esp_get_free_heap_size();
    uint32_t min_free_heap = esp_get_minimum_free_heap_size();

    // 3. Bluetooth Connection & Streaming Information
    const auto& stream = m_ble_receiver.getStreamInfo();
    const char* conn_state = m_ble_receiver.getConnectionStateStr();

    // Print formatted 2 Hz telemetry header to USB Virtual Serial Console
    ESP_LOGI(TAG, "==================== ESP32-C6 BLE AUDIO DIAGNOSTICS #%lu (2 Hz) ====================", m_loop_count);
    ESP_LOGI(TAG, " [SYSTEM]  CPU Core: RISC-V 160MHz | Temp: %.1f °C | Free Heap: %lu B (Min: %lu B)", 
             cpu_temp_celsius, free_heap, min_free_heap);
    ESP_LOGI(TAG, " [BT LINK] Target: Google Pixel 10 | Status: %s | RSSI: %d dBm", 
             conn_state, stream.rssi_dbm);
    ESP_LOGI(TAG, " [AUDIO]   Codec: %s | Format: %lu Hz / %u-ch | Bitrate: %lu kbps | Vol: %d%%",
             stream.codec_name.c_str(), stream.sample_rate, stream.channels, stream.bitrate_kbps, stream.volume_percent);
    ESP_LOGI(TAG, " [DSP HPF] 2nd-Order Butterworth HPF Active (Top Speaker Mode): Cutoff = %.1f Hz (esp-dsp Q31 Fixed-Point)", 
             m_filter.getCutoffFreq());
    ESP_LOGI(TAG, "====================================================================================");
}

} // namespace Diagnostics
