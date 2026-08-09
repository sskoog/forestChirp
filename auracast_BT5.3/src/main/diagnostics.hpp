#pragma once

#include <cstdint>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ble_audio_receiver.hpp"
#include "dsp_filter.hpp"

namespace Diagnostics {

/**
 * @brief 2 Hz System Diagnostic Monitor Task.
 * 
 * Periodically every 500 ms (2 Hz frequency), prints CPU utilization, onboard chip temperature,
 * Bluetooth connection status to Google Pixel 10, and audio streaming parameters over the
 * USB Virtual Serial Port (USB Serial JTAG console).
 */
class DiagnosticMonitor {
public:
    DiagnosticMonitor(Bluetooth::BleAudioReceiver& ble_receiver, Audio::DspHighPassFilter& filter);
    ~DiagnosticMonitor();

    /**
     * @brief Start 2 Hz telemetry diagnostic task.
     * @return esp_err_t ESP_OK on success
     */
    esp_err_t start();

    /**
     * @brief Stop diagnostic task.
     */
    void stop();

private:
    static void taskRoutine(void* pvParameters);
    void printDiagnostics();

    Bluetooth::BleAudioReceiver& m_ble_receiver;
    Audio::DspHighPassFilter& m_filter;
    TaskHandle_t m_task_handle{nullptr};
    bool m_is_running{false};
    uint32_t m_loop_count{0};
};

} // namespace Diagnostics
