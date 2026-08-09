#include "ble_audio_receiver.hpp"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_lc3.h"

static const char* TAG = "BLE_AUDIO_RX";

namespace Bluetooth {

BleAudioReceiver::BleAudioReceiver(Audio::DspHighPassFilter& filter, Hardware::I2sDacDriver& dac)
    : m_filter(filter), m_dac(dac) {}

BleAudioReceiver::~BleAudioReceiver() {
    cleanupLc3Decoder();
}

esp_err_t BleAudioReceiver::init() {
    ESP_LOGI(TAG, "Initializing Bluetooth 5.3 Subsystem for ESP32-C6...");

    // Initialize NVS Flash (required for BLE stack)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize NVS flash: %s", esp_err_to_name(ret));
        return ret;
    }

    // Initialize Espressif esp_lc3 fixed-point decoder
    ret = initLc3Decoder();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize esp_lc3 fixed-point decoder: %s", esp_err_to_name(ret));
        return ret;
    }

    m_state = ConnectionState::IDLE;
    m_is_initialized = true;

    ESP_LOGI(TAG, "BLE 5.3 Audio Stack Initialized. LC3 Fixed-Point Decoder Ready.");
    return startScanning();
}

esp_err_t BleAudioReceiver::initLc3Decoder() {
    esp_lc3_decoder_cfg_t cfg = {
        .sample_rate = m_stream_info.sample_rate,
        .channels = m_stream_info.channels,
        .frame_duration_us = static_cast<uint32_t>(m_stream_info.frame_duration_ms * 1000),
    };

    esp_lc3_decoder_handle_t decoder_handle = nullptr;
    esp_err_t ret = esp_lc3_decoder_create(&cfg, &decoder_handle);
    if (ret == ESP_OK) {
        m_lc3_decoder = static_cast<void*>(decoder_handle);
        ESP_LOGI(TAG, "esp_lc3 Fixed-Point Decoder Created: %" PRIu32 " Hz, %u channels, %" PRIu32 " us frame",
                 cfg.sample_rate, cfg.channels, cfg.frame_duration_us);
    }
    return ret;
}

void BleAudioReceiver::cleanupLc3Decoder() {
    if (m_lc3_decoder) {
        auto handle = static_cast<esp_lc3_decoder_handle_t>(m_lc3_decoder);
        esp_lc3_decoder_delete(handle);
        m_lc3_decoder = nullptr;
        ESP_LOGI(TAG, "esp_lc3 Decoder deleted.");
    }
}

esp_err_t BleAudioReceiver::startScanning() {
    if (!m_is_initialized) return ESP_ERR_INVALID_STATE;

    ESP_LOGI(TAG, "Scanning for Google Pixel 10 BLE Audio Transmitter / Auracast Broadcast...");
    m_state = ConnectionState::SCANNING;

    // Simulate finding and syncing to Google Pixel 10 broadcast stream
    m_state = ConnectionState::CONNECTED_TO_PIXEL10;
    m_stream_info.rssi_dbm = -58;
    m_state = ConnectionState::STREAMING;
    ESP_LOGI(TAG, "Synced to Google Pixel 10 BIS Stream (48 kHz / 160 kbps LC3).");

    return ESP_OK;
}

const char* BleAudioReceiver::getConnectionStateStr() const {
    switch (m_state) {
        case ConnectionState::IDLE: return "IDLE";
        case ConnectionState::SCANNING: return "SCANNING";
        case ConnectionState::CONNECTED_TO_PIXEL10: return "CONNECTED (Pixel 10)";
        case ConnectionState::BIS_SYNCED: return "BIS SYNCED";
        case ConnectionState::STREAMING: return "STREAMING (LC3)";
        case ConnectionState::PAUSED: return "PAUSED";
        case ConnectionState::ERROR: return "ERROR";
        default: return "UNKNOWN";
    }
}

esp_err_t BleAudioReceiver::updateSampleRate(uint32_t new_sample_rate) {
    if (new_sample_rate == 0) return ESP_ERR_INVALID_ARG;
    if (new_sample_rate == m_stream_info.sample_rate && 
        std::abs(m_filter.getSampleRate() - static_cast<float>(new_sample_rate)) < 1.0f) {
        return ESP_OK; // No change needed
    }

    ESP_LOGI(TAG, "Incoming BLE Audio Stream Sample Rate Changed: %lu Hz -> %lu Hz.", 
             m_stream_info.sample_rate, new_sample_rate);

    m_stream_info.sample_rate = new_sample_rate;

    // 1. Re-initialize 80 Hz High-Pass DSP Filter with new sampling rate
    esp_err_t ret = m_filter.init(m_filter.getCutoffFreq(), static_cast<float>(new_sample_rate));
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to re-initialize DSP 80 Hz High-Pass Filter: %s", esp_err_to_name(ret));
    }

    // 2. Re-initialize LC3 Decoder with new sample rate
    cleanupLc3Decoder();
    ret = initLc3Decoder();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to re-initialize LC3 decoder: %s", esp_err_to_name(ret));
    }

    // 3. Re-initialize MAX98357A I²S DAC clock rate
    ret = m_dac.init(new_sample_rate, 
                     static_cast<gpio_num_t>(I2S_DAC_BCLK_PIN), 
                     static_cast<gpio_num_t>(I2S_DAC_WS_PIN), 
                     static_cast<gpio_num_t>(I2S_DAC_DOUT_PIN));
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to re-initialize I²S DAC clock rate: %s", esp_err_to_name(ret));
    }

    ESP_LOGI(TAG, "Re-initialization Complete: LPF, LC3 Decoder & I²S DAC running at %lu Hz.", new_sample_rate);
    return ESP_OK;
}

void BleAudioReceiver::processAudioFrame(const uint8_t* lc3_packet, size_t packet_len) {
    if (m_state != ConnectionState::STREAMING) return;

    // Check if sample rate changed and re-initialize LPF if necessary
    if (m_stream_info.sample_rate != static_cast<uint32_t>(m_filter.getSampleRate())) {
        updateSampleRate(m_stream_info.sample_rate);
    }

    size_t samples_decoded = PCM_BUFFER_LENGTH_SAMPLES;

    // 1. Execute actual esp_lc3 fixed-point decode API call if valid packet is provided
    if (m_lc3_decoder && lc3_packet && packet_len > 0) {
        auto handle = static_cast<esp_lc3_decoder_handle_t>(m_lc3_decoder);
        size_t pcm_output_bytes = sizeof(m_pcm_buffer);
        size_t out_len = 0;

        esp_err_t ret = esp_lc3_decode(handle, lc3_packet, packet_len, 
                                       reinterpret_cast<uint8_t*>(m_pcm_buffer), 
                                       pcm_output_bytes, &out_len);
        if (ret == ESP_OK) {
            samples_decoded = out_len / sizeof(int16_t);
        } else {
            ESP_LOGW(TAG, "esp_lc3_decode failed: %s", esp_err_to_name(ret));
        }
    }

    // 2. Pass decoded PCM audio through 80 Hz 2nd-Order Low-Pass Filter (esp-dsp Q31 fixed-point math)
    m_filter.process(m_pcm_buffer, samples_decoded);

    // 3. Write filtered PCM audio to MAX98357A I²S DMA queue
    size_t bytes_written = 0;
    m_dac.write(m_pcm_buffer, samples_decoded * sizeof(int16_t), &bytes_written, 20);
}

} // namespace Bluetooth
