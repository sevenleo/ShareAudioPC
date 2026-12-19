#pragma once

#include "network/TcpSocket.h"
#include "protocol/Protocol.h"
#include <asio.hpp>
#include <array>
#include <chrono>
#include <memory>
#include <optional>

namespace shareaudio {

class UdpAudioClient {
public:
    static std::unique_ptr<UdpAudioClient> connect(const std::string& host, std::uint16_t tcp_port, StreamCodec codec,
        std::function<bool()> cancelled = {}, std::function<void(std::shared_ptr<TcpSocket>)> track_socket = {},
        std::optional<AudioMode> expected_mode = std::nullopt);
    ~UdpAudioClient();
    Result<std::optional<UdpAudioPacket>> receive();
    void close();
    [[nodiscard]] std::shared_ptr<TcpSocket> control() const { return control_; }

private:
    explicit UdpAudioClient(std::shared_ptr<TcpSocket> control, StreamCodec codec);
    bool send_registration();
    bool is_ack(std::span<const std::uint8_t> bytes) const;
    asio::io_context io_;
    asio::ip::udp::socket socket_ { io_ };
    std::shared_ptr<TcpSocket> control_;
    StreamCodec codec_;
    std::uint64_t session_id_ {};
    std::array<std::uint8_t, 32> registration_ {};
    std::chrono::steady_clock::time_point last_heartbeat_ {};
    std::chrono::steady_clock::time_point last_received_ {};
    std::chrono::steady_clock::time_point last_audio_ {};
    std::chrono::steady_clock::time_point last_source_progress_ {};
    std::optional<std::uint32_t> last_source_sequence_;
};

} // namespace shareaudio
