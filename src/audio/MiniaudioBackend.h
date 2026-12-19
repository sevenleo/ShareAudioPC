#pragma once

#include "audio/IAudioCapture.h"
#include "audio/IAudioPlayback.h"
#include "audio/PcmRateBuffer.h"

#if SHAREAUDIO_ENABLE_MINIAUDIO
#include <miniaudio.h>
#endif

#include <atomic>
#include <chrono>
#include <deque>
#include <memory>
#include <mutex>

namespace shareaudio {

#if SHAREAUDIO_ENABLE_MINIAUDIO

class MiniaudioCapture final : public IAudioCapture {
public:
    MiniaudioCapture();
    ~MiniaudioCapture() override;

    Result<void> initialize(const AudioFormat& format, std::string device_id) override;
    Result<void> start(PcmCallback callback) override;
    void stop() override;
    void shutdown() override;
    [[nodiscard]] std::vector<AudioDevice> devices() const override;
    [[nodiscard]] std::wstring native_output_endpoint_id() const override;

private:
    static void data_callback(ma_device* device, void* output, const void* input, ma_uint32 frame_count);
    static void notification_callback(const ma_device_notification* pNotification);
    void handle_data(const void* input, ma_uint32 frame_count);
    void update_native_output_endpoint_id(const ma_device& device);
    Result<void> ensure_context();
    Result<ma_device_id> find_device_id(const std::string& id) const;

    mutable std::mutex mutex_;
    mutable std::mutex endpoint_mutex_;
    ma_context context_ {};
    ma_device device_ {};
    bool context_initialized_ {};
    bool device_initialized_ {};
    AudioFormat format_;
    std::string device_id_;
    std::wstring native_output_endpoint_id_;
    PcmCallback callback_;
};

class MiniaudioPlayback final : public IAudioPlayback {
public:
    MiniaudioPlayback();
    ~MiniaudioPlayback() override;

    Result<void> initialize(const AudioFormat& format, std::string device_id) override;
    Result<void> start() override;
    Result<void> submit(std::span<const std::uint8_t> pcm) override;
    void set_clock_ratio(double ratio) override;
    void stop() override;
    void shutdown() override;
    [[nodiscard]] std::vector<AudioDevice> devices() const override;
    [[nodiscard]] AudioStats stats() const override;

private:
    static void data_callback(ma_device* device, void* output, const void* input, ma_uint32 frame_count);
    static void notification_callback(const ma_device_notification* pNotification);
    void fill_output(void* output, ma_uint32 frame_count);
    Result<void> ensure_context();
    Result<ma_device_id> find_device_id(const std::string& id) const;
    void shutdown_locked();

    mutable std::mutex lifecycle_mutex_;
    mutable std::mutex mutex_;
    ma_context context_ {};
    ma_device device_ {};
    bool context_initialized_ {};
    std::atomic_bool device_initialized_ { false };
    AudioFormat format_;
    std::string device_id_;
    std::unique_ptr<PcmRateBuffer> buffer_;
    double source_clock_ratio_ { 1.0 };
    double sink_clock_ratio_ { 1.0 };
    std::chrono::steady_clock::time_point clock_anchor_ {};
    std::uint64_t output_frames_ {};
    std::uint64_t anchor_frames_ {};
    AudioStats stats_;
};

#endif

} // namespace shareaudio
