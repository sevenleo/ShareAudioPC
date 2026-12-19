#pragma once

#include "protocol/Protocol.h"
#include <asio.hpp>
#include <array>
#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>

namespace shareaudio {

struct UdpSessionCredentials {
    std::uint64_t id {};
    std::array<std::uint8_t, 16> token {};
    [[nodiscard]] std::string id_hex() const;
    [[nodiscard]] std::string token_hex() const;
};

struct UdpBroadcastResult {
    std::size_t bytes_sent {};
    std::size_t dropped_packets {};
};

class UdpAudioServer {
public:
    ~UdpAudioServer();
    bool start(std::uint16_t port);
    void stop();
    [[nodiscard]] bool running() const { return running_.load(); }
    std::optional<UdpSessionCredentials> add_session(const std::string& peer_address);
    void remove_session(std::uint64_t id);
    void clear_sessions();
    [[nodiscard]] bool session_alive(std::uint64_t id);
    UdpBroadcastResult broadcast(StreamCodec codec, std::span<const std::uint8_t> packet);

private:
    struct Session {
        UdpSessionCredentials credentials;
        asio::ip::address peer_address;
        std::optional<asio::ip::udp::endpoint> endpoint;
        std::chrono::steady_clock::time_point created {};
        std::chrono::steady_clock::time_point last_seen {};
    };
    void receive_loop();
    UdpBroadcastResult send_audio(StreamCodec codec, std::span<const std::uint8_t> payload, std::uint16_t frames);
    asio::io_context io_;
    asio::ip::udp::socket socket_ { io_ };
    std::atomic_bool running_ { false };
    std::thread worker_;
    std::mutex mutex_;
    std::unordered_map<std::uint64_t, Session> sessions_;
    std::uint32_t sequence_ {};
    std::uint32_t timestamp_ {};
};

} // namespace shareaudio
