#include "app/SessionController.h"

#include "audio/AudioAbstractions.h"
#include "audio/MiniaudioBackend.h"
#include "platform/LocalIp.h"
#include "platform/SystemVolume.h"
#include "protocol/Protocol.h"
#include "protocol/HttpChunkSize.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <stdexcept>

namespace shareaudio {
namespace {

constexpr std::size_t max_log_events = 100;

// Sleep in short slices so a stop request returns promptly, and cap the backoff
// so a dropped connection recovers quickly without busy-spinning.
void wait_with_stop(const std::atomic_bool& stop_requested, int delay_ms)
{
    constexpr int slice_ms = 25;
    for (int waited = 0; waited < delay_ms && !stop_requested.load(std::memory_order_relaxed); waited += slice_ms) {
        std::this_thread::sleep_for(std::chrono::milliseconds(std::min(slice_ms, delay_ms - waited)));
    }
}

bool audio_mode_supported(AudioMode mode)
{
    return mode == AudioMode::Balanced || mode == AudioMode::Fast || mode == AudioMode::Efficient;
}

bool volume_mode_supported(VolumeMode mode)
{
    return mode == VolumeMode::Full || mode == VolumeMode::System;
}

} // namespace

SessionController::SessionController(AppConfig config, SessionControllerOptions options)
    : config_(std::move(config))
    , options_(options)
    , recent_(options_.recent_devices_path.empty() ? default_recent_devices_path() : options_.recent_devices_path)
{
    recent_.load();
}

SessionController::~SessionController()
{
    stop();
}

std::unique_ptr<IAudioCapture> SessionController::make_capture() const
{
    if (options_.backend == SessionAudioBackend::Fake) {
        return std::make_unique<GeneratedToneCapture>();
    }
#if SHAREAUDIO_ENABLE_MINIAUDIO
    return std::make_unique<MiniaudioCapture>();
#else
    return std::make_unique<GeneratedToneCapture>();
#endif
}

std::unique_ptr<IAudioPlayback> SessionController::make_playback() const
{
    if (options_.backend == SessionAudioBackend::Fake) {
        return std::make_unique<NullAudioPlayback>();
    }
#if SHAREAUDIO_ENABLE_MINIAUDIO
    return std::make_unique<MiniaudioPlayback>();
#else
    return std::make_unique<NullAudioPlayback>();
#endif
}

Result<void> SessionController::start_sharing(AudioMode mode, std::string capture_device_id, VolumeMode volume_mode)
{
    if (!audio_mode_supported(mode)) {
        return Result<void>::failure(make_error(ErrorCode::NotSupported, "Unsupported audio mode."));
    }
    if (!volume_mode_supported(volume_mode)) {
        return Result<void>::failure(make_error(ErrorCode::NotSupported, "Unsupported volume mode."));
    }
#if !SHAREAUDIO_HAS_LIBOPUS
    if (mode == AudioMode::Efficient) {
        return Result<void>::failure(make_error(ErrorCode::NotSupported, "Efficient AudioMode requires a libopus-enabled build."));
    }
#endif

    {
        std::scoped_lock lock(mutex_);
        if (sharing_active_) {
            return Result<void>::failure(make_error(ErrorCode::InvalidState, "Sharing session is already running."));
        }
        last_error_.clear();
        config_.transmitter.mode = mode;
        config_.transmitter.volume_mode = volume_mode;
        if (receiver_mode_ == SessionMode::Idle) {
            config_.receiver.mode = mode;
        }
        config_.transmitter.capture_device_id = capture_device_id;
        sharing_active_ = true;
        add_log_locked("Starting sharing session.");
    }

    auto capture = make_capture();
    auto init_capture = capture->initialize(config_.audio, capture_device_id);
    if (!init_capture.ok()) {
        stop_sharing();
        return Result<void>::failure(init_capture.error());
    }

    auto server = std::make_unique<PcmBroadcastServer>();
    auto start_server = server->start(config_.transmitter.network.port, mode);
    if (!start_server.ok()) {
        stop_sharing();
        return Result<void>::failure(start_server.error());
    }

    const VolumeMode effective_volume_mode = volume_mode == VolumeMode::System && system_volume_supported()
        ? VolumeMode::System
        : VolumeMode::Full;
    // Queue cap only bounds worst-case backlog when a sink stalls (steady state is
    // near-empty); 256 packets ~ 2.7 s max, large enough to absorb bursts without
    // adding steady-state delay.
    auto transmitter = std::make_unique<PcmTransmitterPipeline>(mode, 256, effective_volume_mode);
    auto* transmitter_ptr = transmitter.get();
    auto* server_ptr = server.get();

    {
        std::scoped_lock lock(mutex_);
        capture_ = std::move(capture);
        server_ = std::move(server);
        transmitter_ = std::move(transmitter);
    }

    system_volume_gain_.store(1.0f, std::memory_order_relaxed);
    local_audio_muted_.store(false, std::memory_order_relaxed);
    const bool volume_monitor_needed = system_volume_supported()
        && (volume_mode == VolumeMode::System || mute_local_audio_requested_.load(std::memory_order_relaxed));
    if (volume_monitor_needed) {
        start_volume_monitor(capture_.get(), transmitter_ptr);
        for (int attempt = 0; attempt < 60 && !volume_monitor_ready_.load(std::memory_order_acquire); ++attempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    } else if (volume_mode == VolumeMode::System) {
        system_volume_tracking_.store(SystemVolumeTrackingState::Unsupported, std::memory_order_relaxed);
        add_log("System VolumeMode is Windows-only; transmitting full captured audio.");
    } else {
        system_volume_tracking_.store(SystemVolumeTrackingState::Disabled, std::memory_order_relaxed);
    }

    transmitter_running_ = true;
    transmitter_worker_ = std::thread([this, transmitter_ptr, server_ptr] {
        while (transmitter_running_) {
            std::vector<std::uint8_t> packet;
            if (transmitter_ptr->try_pop_packet(packet)) {
                server_ptr->broadcast(packet);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    });

    auto start_capture = capture_->start([transmitter_ptr](std::span<const std::uint8_t> pcm) {
        transmitter_ptr->on_captured_pcm(pcm);
    });
    if (!start_capture.ok()) {
        stop_sharing();
        return Result<void>::failure(start_capture.error());
    }

    add_log("Sharing session started.");
    state_changed_.notify_all();
    return Result<void>::success();
}

Result<void> SessionController::stop_sharing()
{
    std::unique_ptr<IAudioCapture> capture;
    std::unique_ptr<PcmBroadcastServer> server;
    std::unique_ptr<PcmTransmitterPipeline> transmitter;
    AudioMode selected_mode = AudioMode::Balanced;
    VolumeMode volume_mode = VolumeMode::Full;
    std::uint16_t port = Defaults::tcp_port;
    {
        std::scoped_lock lock(mutex_);
        if (!sharing_active_ && !capture_ && !server_ && !transmitter_worker_.joinable() && !volume_monitor_worker_.joinable()) {
            return Result<void>::success();
        }
        sharing_active_ = false;
        // Move the pipeline out under the lock so status_snapshot() never sees a
        // half-torn-down unique_ptr; operate on the locals without the lock.
        capture = std::move(capture_);
        server = std::move(server_);
        transmitter = std::move(transmitter_);
        selected_mode = config_.transmitter.mode;
        volume_mode = config_.transmitter.volume_mode;
        port = config_.transmitter.network.port;
        add_log_locked("Stopping sharing session.");
    }

    transmitter_running_ = false;
    stop_volume_monitor();
    if (capture) {
        capture->stop();
    }
    if (transmitter_worker_.joinable()) {
        transmitter_worker_.join();
    }
    if (server) {
        server->stop();
    }

    SessionStatus completed;
    completed.mode = SessionMode::Idle;
    completed.sharing_active = false;
    completed.selected_mode = selected_mode;
    completed.volume_mode = volume_mode;
    completed.system_volume_gain = system_volume_gain_.load(std::memory_order_relaxed);
    completed.system_volume_tracking = system_volume_tracking_.load(std::memory_order_relaxed);
    completed.port = port;
    if (server) {
        const auto server_stats = server->stats();
        completed.connected_clients = server_stats.connected_clients;
        completed.bytes_sent = server_stats.bytes_sent;
        completed.dropped_packets = server_stats.dropped_clients;
    }
    if (transmitter) {
        const auto transmitter_stats = transmitter->stats();
        completed.packets_produced = transmitter_stats.packets_produced;
        completed.dropped_packets += transmitter_stats.dropped_packets;
    }

    {
        std::scoped_lock lock(mutex_);
        last_completed_status_.selected_mode = completed.selected_mode;
        last_completed_status_.volume_mode = completed.volume_mode;
        last_completed_status_.system_volume_gain = completed.system_volume_gain;
        last_completed_status_.system_volume_tracking = completed.system_volume_tracking;
        last_completed_status_.port = completed.port;
        last_completed_status_.connected_clients = completed.connected_clients;
        last_completed_status_.bytes_sent = completed.bytes_sent;
        last_completed_status_.packets_produced = completed.packets_produced;
        last_completed_status_.dropped_packets = completed.dropped_packets;
        if (receiver_mode_ == SessionMode::Idle) {
            last_completed_status_.mode = SessionMode::Idle;
            last_completed_status_.sharing_active = false;
        }
        add_log_locked("Sharing session stopped.");
    }
    state_changed_.notify_all();
    return Result<void>::success();
}

Result<void> SessionController::set_volume_mode(VolumeMode volume_mode)
{
    if (!volume_mode_supported(volume_mode)) {
        return Result<void>::failure(make_error(ErrorCode::NotSupported, "Unsupported volume mode."));
    }

    IAudioCapture* capture = nullptr;
    if (volume_mode == VolumeMode::System
        && mute_local_audio_requested_.load(std::memory_order_relaxed)) {
        const auto unmute_result = set_local_audio_muted(false);
        if (!unmute_result.ok()) {
            return unmute_result;
        }
    }

    PcmTransmitterPipeline* transmitter = nullptr;
    bool sharing_active = false;
    {
        std::scoped_lock lock(mutex_);
        if (config_.transmitter.volume_mode == volume_mode) {
            return Result<void>::success();
        }

        sharing_active = sharing_active_;
        capture = capture_.get();
        transmitter = transmitter_.get();
        if (sharing_active && (capture == nullptr || transmitter == nullptr)) {
            return Result<void>::failure(make_error(ErrorCode::InvalidState, "Sharing audio pipeline is unavailable."));
        }

        config_.transmitter.volume_mode = volume_mode;
    }

    if (!sharing_active) {
        return Result<void>::success();
    }

    if (volume_mode == VolumeMode::Full) {
        transmitter->set_volume_mode(VolumeMode::Full);
        system_volume_gain_.store(1.0f, std::memory_order_relaxed);
        system_volume_tracking_.store(SystemVolumeTrackingState::Disabled, std::memory_order_relaxed);
        if (!mute_local_audio_requested_.load(std::memory_order_relaxed)) {
            stop_volume_monitor();
        } else if (!volume_monitor_running_.load(std::memory_order_acquire)) {
            start_volume_monitor(capture, transmitter);
        }
        add_log("System volume tracking disabled; transmitting full captured audio.");
    } else if (system_volume_supported()) {
        transmitter->set_volume_mode(VolumeMode::System);
        transmitter->set_volume_gain(1.0f);
        system_volume_gain_.store(1.0f, std::memory_order_relaxed);
        if (!volume_monitor_running_.load(std::memory_order_acquire)) {
            start_volume_monitor(capture, transmitter);
        }
        add_log("System volume tracking enabled.");
    } else {
        transmitter->set_volume_mode(VolumeMode::Full);
        transmitter->set_volume_gain(1.0f);
        system_volume_gain_.store(1.0f, std::memory_order_relaxed);
        system_volume_tracking_.store(SystemVolumeTrackingState::Unsupported, std::memory_order_relaxed);
        add_log("System VolumeMode is Windows-only; transmitting full captured audio.");
    }

    state_changed_.notify_all();
    return Result<void>::success();
}

Result<void> SessionController::set_local_audio_muted(bool muted)
{
    if (muted && !system_volume_supported()) {
        return Result<void>::failure(make_error(ErrorCode::NotSupported, "Local audio mute is supported on Windows only."));
    }

    if (muted) {
        const auto full_volume_result = set_volume_mode(VolumeMode::Full);
        if (!full_volume_result.ok()) {
            return full_volume_result;
        }
    }

    IAudioCapture* capture = nullptr;
    PcmTransmitterPipeline* transmitter = nullptr;
    VolumeMode volume_mode = VolumeMode::Full;
    bool sharing_active = false;
    {
        std::scoped_lock lock(mutex_);
        sharing_active = sharing_active_;
        capture = capture_.get();
        transmitter = transmitter_.get();
        volume_mode = config_.transmitter.volume_mode;
        if (sharing_active && (capture == nullptr || transmitter == nullptr)) {
            return Result<void>::failure(make_error(ErrorCode::InvalidState, "Sharing audio pipeline is unavailable."));
        }
        mute_local_audio_requested_.store(muted, std::memory_order_relaxed);
    }

    if (!sharing_active) {
        local_audio_muted_.store(false, std::memory_order_relaxed);
    } else if (muted && !volume_monitor_running_.load(std::memory_order_acquire)) {
        start_volume_monitor(capture, transmitter);
    } else if (!muted && volume_mode == VolumeMode::Full) {
        stop_volume_monitor();
        system_volume_tracking_.store(SystemVolumeTrackingState::Disabled, std::memory_order_relaxed);
    }

    state_changed_.notify_all();
    return Result<void>::success();
}

Result<void> SessionController::start_listening(std::string host, std::string playback_device_id)
{
    if (host.empty()) {
        return Result<void>::failure(make_error(ErrorCode::InvalidArgument, "Host/IP is required."));
    }
    if (!options_.allow_self_connection) {
        auto local = is_local_address(host);
        if (!local.ok()) {
            return Result<void>::failure(local.error());
        }
        if (local.value()) {
            return Result<void>::failure(make_error(ErrorCode::InvalidArgument, "Refusing to connect receiver to this same machine."));
        }
    }

    bool join_stale_listener = false;
    {
        std::scoped_lock lock(mutex_);
        if (receiver_mode_ == SessionMode::Idle && listener_worker_.joinable()) {
            listener_stop_requested_ = true;
            join_stale_listener = true;
        }
    }
    if (join_stale_listener && listener_worker_.joinable()) {
        listener_worker_.join();
    }

    {
        std::scoped_lock lock(mutex_);
        if (receiver_mode_ != SessionMode::Idle) {
            return Result<void>::failure(make_error(ErrorCode::InvalidState, "Receiver session is already running."));
        }
        last_error_.clear();
        has_detected_mode_ = false;
        config_.receiver.host = host;
        config_.receiver.playback_device_id = playback_device_id;
        receiver_mode_ = SessionMode::Connecting;
        add_log_locked("Connecting to transmitter.");
    }

    listener_stop_requested_ = false;
    listener_worker_ = std::thread([this, host = std::move(host), playback_device_id = std::move(playback_device_id)] {
        int retry_attempt = 0;
        // Short exponential backoff (50..1000 ms) so a dropped connection recovers
        // fast instead of always waiting ~1.5 s per attempt.
        auto wait_for_retry = [&retry_attempt, this] {
            const int delay_ms = std::min(1000, 50 << std::min(retry_attempt, 5));
            ++retry_attempt;
            wait_with_stop(listener_stop_requested_, delay_ms);
        };
        while (!listener_stop_requested_) {
            {
                std::scoped_lock lock(mutex_);
                receiver_mode_ = SessionMode::Connecting;
                add_log_locked("Connecting to transmitter...");
            }
            state_changed_.notify_all();

            auto connected = TcpSocket::connect_to(host, config_.receiver.port);
            if (!connected.ok()) {
                set_error("Connection failed: " + connected.error().message + ". Retrying...");
                wait_for_retry();
                continue;
            }

            auto socket = std::make_shared<TcpSocket>(std::move(connected.value()));
            {
                std::scoped_lock lock(mutex_);
                receiver_socket_ = socket;
            }

            StreamHeader header;
            bool is_native = false;
            bool is_http = false;
            bool http_parse_success = false;

            auto header_bytes = socket->receive_with_timeout(ProtocolWriter::stream_header_size, 300);
            if (header_bytes.ok()) {
                auto parsed = ProtocolReader::parse_stream_header(header_bytes.value());
                if (parsed.ok()) {
                    header = parsed.value();
                    is_native = true;
                }
            }

            if (!is_native) {
                socket->close();
                auto info_conn = TcpSocket::connect_to(host, config_.receiver.port);
                if (info_conn.ok()) {
                    auto info_socket = std::make_shared<TcpSocket>(std::move(info_conn.value()));
                    std::string req = "GET /info HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n";
                    auto sent = info_socket->send_all(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(req.data()), req.size()));
                    if (sent.ok()) {
                        std::string res;
                        while (info_socket->valid() && res.size() < 4096) {
                            auto byte = info_socket->receive_with_timeout(1, 1000);
                            if (!byte.ok() || byte.value().empty()) {
                                break;
                            }
                            res.push_back(static_cast<char>(byte.value()[0]));
                        }

                        auto separator = res.find("\r\n\r\n");
                        if (separator != std::string::npos) {
                            std::string body = res.substr(separator + 4);

                            std::string codec_val = "pcm";
                            auto codec_idx = body.find("\"codec\"");
                            if (codec_idx != std::string::npos) {
                                auto colon_idx = body.find(":", codec_idx);
                                if (colon_idx != std::string::npos) {
                                    auto quote1 = body.find("\"", colon_idx);
                                    if (quote1 != std::string::npos) {
                                        auto quote2 = body.find("\"", quote1 + 1);
                                        if (quote2 != std::string::npos) {
                                            codec_val = body.substr(quote1 + 1, quote2 - (quote1 + 1));
                                        }
                                    }
                                }
                            }

                            // chunkSize comes from an untrusted peer: accept only the known
                            // packet sizes, otherwise fall back to a safe default, and never
                            // let stoul throw inside the listener thread.
                            std::uint32_t chunk_size = Defaults::balanced_packet_bytes;
                            auto chunk_idx = body.find("\"chunkSize\"");
                            if (chunk_idx != std::string::npos) {
                                auto colon_idx = body.find(":", chunk_idx);
                                if (colon_idx != std::string::npos) {
                                    std::string val_str;
                                    for (std::size_t i = colon_idx + 1; i < body.size(); ++i) {
                                        char c = body[i];
                                        if (std::isdigit(static_cast<unsigned char>(c))) {
                                            val_str.push_back(c);
                                        } else if (!val_str.empty() && (std::isspace(static_cast<unsigned char>(c)) || c == ',' || c == '}')) {
                                            break;
                                        }
                                    }
                                    chunk_size = http_pcm_chunk_size(val_str);
                                }
                            }

                            header.codec = (codec_val == "opus") ? StreamCodec::Opus : StreamCodec::PcmS16Le;
                            header.mode = (header.codec == StreamCodec::Opus)
                                ? AudioMode::Efficient
                                : ((chunk_size == 1024) ? AudioMode::Fast : AudioMode::Balanced);
                            header.packet_size = chunk_size;
                            header.channels = 2;
                            header.bytes_per_sample = 2;
                            header.sample_rate = 48000;
                            is_http = true;
                            http_parse_success = true;
                        }
                    }
                    info_socket->close();
                }
            }

            if (!is_native && !http_parse_success) {
                set_error("Failed to parse stream metadata (SAL1 or HTTP /info). Retrying...");
                socket->close();
                wait_for_retry();
                continue;
            }

            if (is_http) {
                auto stream_conn = TcpSocket::connect_to(host, config_.receiver.port);
                if (!stream_conn.ok()) {
                    set_error("HTTP stream connection failed: " + stream_conn.error().message + ". Retrying...");
                    wait_for_retry();
                    continue;
                }
                socket = std::make_shared<TcpSocket>(std::move(stream_conn.value()));
                {
                    std::scoped_lock lock(mutex_);
                    receiver_socket_ = socket;
                }

                std::string req = "GET /stream HTTP/1.1\r\nHost: " + host + "\r\nConnection: keep-alive\r\n\r\n";
                auto sent = socket->send_all(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(req.data()), req.size()));
                if (!sent.ok()) {
                    set_error("HTTP GET /stream request failed: " + sent.error().message + ". Retrying...");
                    socket->close();
                    wait_for_retry();
                    continue;
                }

                std::string http_res;
                bool found_sep = false;
                while (socket->valid() && http_res.size() < 4096) {
                    auto byte = socket->receive_with_timeout(1, 2000);
                    if (!byte.ok() || byte.value().empty()) {
                        break;
                    }
                    http_res.push_back(static_cast<char>(byte.value()[0]));
                    if (http_res.size() >= 4 && http_res.substr(http_res.size() - 4) == "\r\n\r\n") {
                        found_sep = true;
                        break;
                    }
                }

                if (!found_sep) {
                    set_error("HTTP stream response headers malformed. Retrying...");
                    socket->close();
                    wait_for_retry();
                    continue;
                }
            }

            if (header.codec != StreamCodec::PcmS16Le && header.codec != StreamCodec::Opus) {
                set_error("This build only supports PCM and Opus streams.");
                socket->close();
                break;
            }

            auto playback = make_playback();
            auto init_playback = playback->initialize(config_.audio, playback_device_id);
            if (!init_playback.ok()) {
                set_error("Playback initialization failed: " + init_playback.error().message);
                socket->close();
                break; // Fatal error: do not retry
            }

            // Jitter capacity = 8 packets (~85 ms Balanced, ~4 Opus frames): enough to
            // hide network jitter without adding avoidable playback latency.
            auto receiver = std::make_unique<PcmReceiverPipeline>(*playback, header.packet_size * 8, header.mode);
            auto start_playback = receiver->start();
            if (!start_playback.ok()) {
                set_error("Playback start failed: " + start_playback.error().message);
                socket->close();
                break; // Fatal error: do not retry
            }

            {
                std::scoped_lock lock(mutex_);
                playback_ = std::move(playback);
                receiver_ = std::move(receiver);
                detected_mode_ = header.mode;
                has_detected_mode_ = true;
                receiver_mode_ = SessionMode::Listening;
                config_.receiver.mode = header.mode;
                add_log_locked("Listening session started.");
            }
            {
                std::scoped_lock lock(mutex_);
                recent_.add(host);
            }
            state_changed_.notify_all();
            retry_attempt = 0;

            const auto packet_size = static_cast<std::size_t>(header.packet_size);
            bool connection_lost = false;
            while (!listener_stop_requested_) {
                std::vector<std::uint8_t> raw_payload;
                if (header.codec == StreamCodec::Opus) {
                    // Read 2-byte length prefix
                    auto length_bytes = socket->receive_exact(2);
                    if (!length_bytes.ok()) {
                        if (!listener_stop_requested_) {
                            set_error("Connection lost (length header): " + length_bytes.error().message + ". Retrying...");
                            connection_lost = true;
                        }
                        break;
                    }
                    auto decoded_len = ProtocolReader::decode_opus_length(length_bytes.value());
                    if (!decoded_len.ok()) {
                        set_error("Malformed Opus frame length: " + decoded_len.error().message + ". Retrying...");
                        connection_lost = true;
                        break;
                    }
                    // Read exact Opus frame bytes
                    auto frame_bytes = socket->receive_exact(decoded_len.value());
                    if (!frame_bytes.ok()) {
                        if (!listener_stop_requested_) {
                            set_error("Connection lost (Opus frame): " + frame_bytes.error().message + ". Retrying...");
                            connection_lost = true;
                        }
                        break;
                    }
                    raw_payload = std::move(frame_bytes.value());
                } else {
                    auto pcm_bytes = socket->receive_exact(packet_size);
                    if (!pcm_bytes.ok()) {
                        if (!listener_stop_requested_) {
                            set_error("Connection lost: " + pcm_bytes.error().message + ". Retrying...");
                            connection_lost = true;
                        }
                        break;
                    }
                    raw_payload = std::move(pcm_bytes.value());
                }

                Result<void> received = Result<void>::success();
                Result<void> pumped = Result<void>::success();
                {
                    std::scoped_lock lock(mutex_);
                    if (receiver_) {
                        received = receiver_->receive_pcm(raw_payload);
                        std::size_t play_bytes = (header.codec == StreamCodec::Opus) ? Defaults::opus_pcm_frame_bytes : packet_size;
                        pumped = receiver_->pump_playback(play_bytes);
                    }
                }
                if (!received.ok()) {
                    set_error("Receive error: " + received.error().message + ". Retrying...");
                    connection_lost = true;
                    break;
                }
                if (!pumped.ok()) {
                    set_error("Playback pump error: " + pumped.error().message + ". Retrying...");
                    connection_lost = true;
                    break;
                }
            }

            // Save final stats for this attempt before cleanup
            {
                std::scoped_lock lock(mutex_);
                if (receiver_) {
                    const auto receiver_stats = receiver_->stats();
                    last_completed_status_.bytes_received = receiver_stats.bytes_received;
                    last_completed_status_.bytes_played = receiver_stats.bytes_played;
                    last_completed_status_.underruns = receiver_stats.buffer.underruns + receiver_stats.playback.underruns;
                    last_completed_status_.jitter_buffer_depth = receiver_stats.buffer.depth_bytes;
                }
            }

            // Cleanup for this attempt
            if (playback_) {
                playback_->stop();
            }
            socket->close();

            {
                std::scoped_lock lock(mutex_);
                playback_.reset();
                receiver_.reset();
                receiver_socket_.reset();
                has_detected_mode_ = false;
            }

            if (!connection_lost) {
                break;
            }
        }

        finish_listening();
    });

    state_changed_.notify_all();
    return Result<void>::success();
}

Result<void> SessionController::stop_listening()
{
    {
        std::scoped_lock lock(mutex_);
        if (receiver_mode_ == SessionMode::Idle && !listener_worker_.joinable()) {
            return Result<void>::success();
        }
        listener_stop_requested_ = true;
        if (receiver_socket_) {
            receiver_socket_->close();
        }
        add_log_locked("Stopping listening session.");
    }

    if (listener_worker_.joinable()) {
        listener_worker_.join();
    }
    return Result<void>::success();
}

Result<void> SessionController::stop()
{
    stop_listening();
    stop_sharing();
    return Result<void>::success();
}

std::vector<std::string> SessionController::list_local_ips() const
{
    auto addresses = list_local_ip_addresses();
    if (!addresses.ok()) {
        return {};
    }
    return addresses.value();
}

std::vector<AudioDevice> SessionController::list_capture_devices() const
{
    auto capture = make_capture();
    return capture->devices();
}

std::vector<AudioDevice> SessionController::list_playback_devices() const
{
    auto playback = make_playback();
    return playback->devices();
}

SessionStatus SessionController::status_snapshot() const
{
    std::scoped_lock lock(mutex_);
    SessionStatus status;
    if (!sharing_active_ && receiver_mode_ == SessionMode::Idle) {
        status = last_completed_status_;
    }
    status.mode = derived_mode_locked();
    status.sharing_active = sharing_active_;
    status.receiver_connecting = receiver_mode_ == SessionMode::Connecting;
    status.receiver_listening = receiver_mode_ == SessionMode::Listening;
    status.mute_local_audio_requested = mute_local_audio_requested_.load(std::memory_order_relaxed);
    status.local_audio_muted = sharing_active_ && local_audio_muted_.load(std::memory_order_relaxed);
    status.selected_mode = config_.transmitter.mode;
    status.volume_mode = config_.transmitter.volume_mode;
    if (sharing_active_) {
        status.system_volume_gain = system_volume_gain_.load(std::memory_order_relaxed);
        status.system_volume_tracking = system_volume_tracking_.load(std::memory_order_relaxed);
    }
    status.detected_mode = detected_mode_;
    status.has_detected_mode = has_detected_mode_;
    status.host = config_.receiver.host;
    status.port = sharing_active_ ? config_.transmitter.network.port : config_.receiver.port;
    status.last_error = last_error_;
    status.log_events = log_events_;

    if (server_) {
        const auto server_stats = server_->stats();
        status.connected_clients = server_stats.connected_clients;
        status.bytes_sent = server_stats.bytes_sent;
        status.dropped_packets = server_stats.dropped_clients;
    }
    if (transmitter_) {
        const auto transmitter_stats = transmitter_->stats();
        status.packets_produced = transmitter_stats.packets_produced;
        status.dropped_packets += transmitter_stats.dropped_packets;
    }
    if (receiver_) {
        const auto receiver_stats = receiver_->stats();
        status.bytes_received = receiver_stats.bytes_received;
        status.bytes_played = receiver_stats.bytes_played;
        status.underruns = receiver_stats.buffer.underruns + receiver_stats.playback.underruns;
        status.jitter_buffer_depth = receiver_stats.buffer.depth_bytes;
    }
    return status;
}

AppConfig SessionController::config_snapshot() const
{
    std::scoped_lock lock(mutex_);
    return config_;
}

std::vector<std::string> SessionController::recent_devices() const
{
    std::scoped_lock lock(mutex_);
    return recent_.entries();
}

bool SessionController::wait_until_idle(std::chrono::milliseconds timeout)
{
    std::unique_lock lock(mutex_);
    return state_changed_.wait_for(lock, timeout, [this] {
        return !sharing_active_ && receiver_mode_ == SessionMode::Idle;
    });
}

void SessionController::set_error(std::string message)
{
    std::scoped_lock lock(mutex_);
    last_error_ = std::move(message);
    if (!last_error_.empty()) {
        add_log_locked("Error: " + last_error_);
    }
}

void SessionController::add_log(std::string message)
{
    std::scoped_lock lock(mutex_);
    add_log_locked(message);
}

void SessionController::add_log_locked(const std::string& message)
{
    log_events_.push_back(message);
    if (log_events_.size() > max_log_events) {
        log_events_.erase(log_events_.begin(), log_events_.begin() + static_cast<std::ptrdiff_t>(log_events_.size() - max_log_events));
    }
}

void SessionController::start_volume_monitor(IAudioCapture* capture, PcmTransmitterPipeline* transmitter)
{
    stop_volume_monitor();
    volume_monitor_ready_.store(false, std::memory_order_release);
    volume_monitor_running_.store(true, std::memory_order_release);

    volume_monitor_worker_ = std::thread([this, capture, transmitter] {
        SystemVolumeReader reader;
        std::wstring bound_endpoint;
        bool has_valid_gain = false;
        bool volume_failure_logged = false;
        bool volume_active_logged = false;
        bool mute_applied = false;
        bool previous_mute = false;

        auto restore_local_audio = [&] {
            if (!mute_applied) {
                return;
            }
            const auto restored = reader.set_muted(previous_mute);
            if (!restored.ok()) {
                add_log("Failed to restore local audio mute state. " + restored.error().message);
            }
            mute_applied = false;
            local_audio_muted_.store(false, std::memory_order_relaxed);
        };

        while (volume_monitor_running_.load(std::memory_order_acquire)) {
            bool follow_system_volume = false;
            {
                std::scoped_lock lock(mutex_);
                follow_system_volume = config_.transmitter.volume_mode == VolumeMode::System;
            }

            const std::wstring endpoint_id = capture->native_output_endpoint_id();
            Result<void> endpoint_result = Result<void>::failure(
                make_error(ErrorCode::AudioError, "The active WASAPI output endpoint is unavailable."));

            if (!endpoint_id.empty()) {
                if (endpoint_id != bound_endpoint) {
                    restore_local_audio();
                    reader.reset();
                    endpoint_result = reader.bind(endpoint_id);
                    bound_endpoint = endpoint_result.ok() ? endpoint_id : std::wstring {};
                } else {
                    endpoint_result = Result<void>::success();
                }
            }

            bool mute_requested = mute_local_audio_requested_.load(std::memory_order_relaxed);
            if (!endpoint_result.ok()) {
                if (mute_requested) {
                    mute_local_audio_requested_.store(false, std::memory_order_relaxed);
                    local_audio_muted_.store(false, std::memory_order_relaxed);
                    add_log("Local audio mute unavailable; local playback remains enabled. " + endpoint_result.error().message);
                    mute_requested = false;
                }
            } else if (mute_requested && !mute_applied) {
                const auto previous = reader.read_muted();
                if (!previous.ok()) {
                    mute_local_audio_requested_.store(false, std::memory_order_relaxed);
                    local_audio_muted_.store(false, std::memory_order_relaxed);
                    add_log("Local audio mute unavailable; local playback remains enabled. " + previous.error().message);
                    mute_requested = false;
                } else {
                    previous_mute = previous.value();
                    const auto muted = previous_mute ? Result<void>::success() : reader.set_muted(true);
                    if (muted.ok()) {
                        mute_applied = true;
                        local_audio_muted_.store(true, std::memory_order_relaxed);
                        add_log("Local audio muted; remote streaming remains active.");
                    } else {
                        mute_local_audio_requested_.store(false, std::memory_order_relaxed);
                        local_audio_muted_.store(false, std::memory_order_relaxed);
                        add_log("Local audio mute unavailable; local playback remains enabled. " + muted.error().message);
                        mute_requested = false;
                    }
                }
            } else if (mute_requested && mute_applied) {
                const auto current = reader.read_muted();
                if (!current.ok()) {
                    mute_local_audio_requested_.store(false, std::memory_order_relaxed);
                    restore_local_audio();
                    add_log("Local audio mute monitoring failed; the option was disabled. " + current.error().message);
                    mute_requested = false;
                } else if (!current.value()) {
                    mute_local_audio_requested_.store(false, std::memory_order_relaxed);
                    mute_applied = false;
                    local_audio_muted_.store(false, std::memory_order_relaxed);
                    add_log("Local audio was unmuted in Windows; the option was disabled.");
                    mute_requested = false;
                }
            } else if (!mute_requested && mute_applied) {
                restore_local_audio();
                add_log("Local audio mute state restored.");
            }

            if (follow_system_volume) {
                Result<float> gain_result = endpoint_result.ok()
                    ? reader.read_gain(local_audio_muted_.load(std::memory_order_relaxed))
                    : Result<float>::failure(endpoint_result.error());
                if (gain_result.ok()) {
                    const float gain = gain_result.value();
                    transmitter->set_volume_gain(gain);
                    system_volume_gain_.store(gain, std::memory_order_relaxed);
                    system_volume_tracking_.store(SystemVolumeTrackingState::Active, std::memory_order_relaxed);
                    has_valid_gain = true;
                    if (volume_failure_logged) {
                        add_log("System volume tracking restored.");
                        volume_failure_logged = false;
                        volume_active_logged = true;
                    } else if (!volume_active_logged) {
                        add_log("System volume tracking active.");
                        volume_active_logged = true;
                    }
                } else {
                    if (!has_valid_gain) {
                        transmitter->set_volume_gain(1.0f);
                        system_volume_gain_.store(1.0f, std::memory_order_relaxed);
                    }
                    system_volume_tracking_.store(SystemVolumeTrackingState::Fallback, std::memory_order_relaxed);
                    if (!volume_failure_logged) {
                        add_log("System volume tracking unavailable; keeping "
                            + std::string(has_valid_gain ? "the last valid gain. " : "full volume. ")
                            + gain_result.error().message);
                        volume_failure_logged = true;
                    }
                }
            } else {
                has_valid_gain = false;
                volume_failure_logged = false;
                volume_active_logged = false;
                system_volume_gain_.store(1.0f, std::memory_order_relaxed);
                system_volume_tracking_.store(SystemVolumeTrackingState::Disabled, std::memory_order_relaxed);
            }

            volume_monitor_ready_.store(true, std::memory_order_release);
            if (!follow_system_volume
                && !mute_local_audio_requested_.load(std::memory_order_relaxed)
                && !mute_applied) {
                break;
            }
            for (int wait_step = 0;
                 wait_step < 10 && volume_monitor_running_.load(std::memory_order_acquire);
                 ++wait_step) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }

        restore_local_audio();
        volume_monitor_running_.store(false, std::memory_order_release);
    });
}

void SessionController::stop_volume_monitor()
{
    volume_monitor_running_.store(false, std::memory_order_release);
    if (volume_monitor_worker_.joinable()) {
        volume_monitor_worker_.join();
    }
    volume_monitor_ready_.store(false, std::memory_order_release);
}

void SessionController::finish_listening()
{
    SessionStatus completed;
    {
        std::scoped_lock lock(mutex_);
        completed.mode = SessionMode::Idle;
        completed.sharing_active = sharing_active_;
        completed.receiver_connecting = false;
        completed.receiver_listening = false;
        completed.selected_mode = config_.transmitter.mode;
        completed.volume_mode = config_.transmitter.volume_mode;
        completed.system_volume_gain = system_volume_gain_.load(std::memory_order_relaxed);
        completed.system_volume_tracking = system_volume_tracking_.load(std::memory_order_relaxed);
        completed.detected_mode = detected_mode_;
        completed.has_detected_mode = has_detected_mode_;
        completed.host = config_.receiver.host;
        completed.port = config_.receiver.port;
        completed.last_error = last_error_;
        if (receiver_) {
            const auto receiver_stats = receiver_->stats();
            completed.bytes_received = receiver_stats.bytes_received;
            completed.bytes_played = receiver_stats.bytes_played;
            completed.underruns = receiver_stats.buffer.underruns + receiver_stats.playback.underruns;
            completed.jitter_buffer_depth = receiver_stats.buffer.depth_bytes;
        } else {
            completed.bytes_received = last_completed_status_.bytes_received;
            completed.bytes_played = last_completed_status_.bytes_played;
            completed.underruns = last_completed_status_.underruns;
            completed.jitter_buffer_depth = last_completed_status_.jitter_buffer_depth;
        }
    }

    if (playback_) {
        playback_->stop();
    }
    if (receiver_socket_) {
        receiver_socket_->close();
    }

    {
        std::scoped_lock lock(mutex_);
        playback_.reset();
        receiver_.reset();
        receiver_socket_.reset();
        receiver_mode_ = SessionMode::Idle;
        last_completed_status_ = completed;
        add_log_locked("Listening session stopped.");
    }
    state_changed_.notify_all();
}

SessionMode SessionController::derived_mode_locked() const
{
    if (sharing_active_) {
        if (receiver_mode_ == SessionMode::Connecting) {
            return SessionMode::SharingConnecting;
        }
        if (receiver_mode_ == SessionMode::Listening) {
            return SessionMode::SharingListening;
        }
        return SessionMode::Sharing;
    }
    return receiver_mode_;
}

const char* to_string(SessionMode mode)
{
    switch (mode) {
    case SessionMode::Idle:
        return "idle";
    case SessionMode::Sharing:
        return "sharing";
    case SessionMode::Connecting:
        return "connecting";
    case SessionMode::Listening:
        return "listening";
    case SessionMode::SharingConnecting:
        return "sharing_connecting";
    case SessionMode::SharingListening:
        return "sharing_listening";
    }
    return "idle";
}

const char* to_string(SystemVolumeTrackingState state)
{
    switch (state) {
    case SystemVolumeTrackingState::Disabled:
        return "disabled";
    case SystemVolumeTrackingState::Active:
        return "active";
    case SystemVolumeTrackingState::Fallback:
        return "fallback";
    case SystemVolumeTrackingState::Unsupported:
        return "unsupported";
    }
    return "disabled";
}

} // namespace shareaudio
