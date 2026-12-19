#include "network/UdpAudioClient.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <thread>

namespace shareaudio {
namespace {

std::optional<std::string> http_json(const std::shared_ptr<TcpSocket>& socket, const std::string& path, const std::string& host)
{
    const std::string request = "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: keep-alive\r\n\r\n";
    if (!socket->send_all({reinterpret_cast<const std::uint8_t*>(request.data()), request.size()}).ok()) return std::nullopt;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(900);
    const auto remaining_ms = [&]() -> std::uint32_t {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        return remaining > 0 ? static_cast<std::uint32_t>(remaining) : 0;
    };
    std::string headers;
    while (headers.size() < 4096 && !headers.ends_with("\r\n\r\n")) {
        const auto remaining = remaining_ms();
        if (remaining == 0) return std::nullopt;
        auto byte = socket->receive_with_timeout(1, remaining);
        if (!byte.ok() || byte.value().empty()) return std::nullopt;
        headers.push_back(static_cast<char>(byte.value()[0]));
        if (headers.size() == 4 && headers != "HTTP") return std::nullopt;
    }
    if (!headers.starts_with("HTTP/1.1 200 ") || !headers.ends_with("\r\n\r\n")) return std::nullopt;
    const auto field = headers.find("Content-Length:");
    if (field == std::string::npos) return std::nullopt;
    const auto start = headers.find_first_of("0123456789", field + 15);
    if (start == std::string::npos) return std::nullopt;
    std::size_t length {};
    auto parsed = std::from_chars(headers.data() + start, headers.data() + headers.size(), length);
    if (parsed.ec != std::errc() || length == 0 || length > 4096) return std::nullopt;
    const auto remaining = remaining_ms();
    if (remaining == 0) return std::nullopt;
    auto body = socket->receive_with_timeout(length, remaining);
    if (!body.ok()) return std::nullopt;
    return std::string(body.value().begin(), body.value().end());
}

std::optional<std::string> json_string(const std::string& json, const std::string& key)
{
    const auto field = json.find("\"" + key + "\"");
    if (field == std::string::npos) return std::nullopt;
    const auto colon = json.find(':', field + key.size() + 2);
    if (colon == std::string::npos) return std::nullopt;
    const auto start = json.find('"', colon + 1);
    if (start == std::string::npos) return std::nullopt;
    const auto end = json.find('"', start + 1);
    if (end == std::string::npos) return std::nullopt;
    return json.substr(start + 1, end - start - 1);
}

std::optional<unsigned> json_number(const std::string& json, const std::string& key, std::size_t from = 0)
{
    const auto field = json.find("\"" + key + "\"", from);
    if (field == std::string::npos) return std::nullopt;
    const auto colon = json.find(':', field + key.size() + 2);
    if (colon == std::string::npos) return std::nullopt;
    const auto start = json.find_first_not_of(" \t\r\n", colon + 1);
    if (start == std::string::npos) return std::nullopt;
    unsigned value {};
    auto parsed = std::from_chars(json.data() + start, json.data() + json.size(), value);
    if (parsed.ec != std::errc()) return std::nullopt;
    return value;
}

bool parse_hex(const std::string& input, std::span<std::uint8_t> output)
{
    if (input.size() != output.size() * 2) return false;
    for (std::size_t i = 0; i < output.size(); ++i) {
        unsigned value {};
        const char* begin = input.data() + i * 2;
        auto result = std::from_chars(begin, begin + 2, value, 16);
        if (result.ec != std::errc() || result.ptr != begin + 2) return false;
        output[i] = static_cast<std::uint8_t>(value);
    }
    return true;
}

} // namespace

UdpAudioClient::UdpAudioClient(std::shared_ptr<TcpSocket> control, StreamCodec codec)
    : control_(std::move(control)), codec_(codec)
{
}

UdpAudioClient::~UdpAudioClient() { close(); }

std::unique_ptr<UdpAudioClient> UdpAudioClient::connect(const std::string& host, std::uint16_t tcp_port, StreamCodec codec,
    std::function<bool()> cancelled, std::function<void(std::shared_ptr<TcpSocket>)> track_socket,
    std::optional<AudioMode> expected_mode)
{
    if (cancelled && cancelled()) return {};
    auto info_connection = TcpSocket::connect_to(host, tcp_port, cancelled);
    if (!info_connection.ok()) return {};
    auto info_socket = std::make_shared<TcpSocket>(std::move(info_connection.value()));
    if (track_socket) track_socket(info_socket);
    auto info = http_json(info_socket, "/info", host);
    info_socket->close();
    if (track_socket) track_socket({});
    if (cancelled && cancelled()) return {};
    if (!info) return {};
    const auto udp = info->find("\"udp\"");
    if (udp == std::string::npos) return {};
    auto version = json_number(*info, "version", udp);
    auto port = json_number(*info, "port", udp);
    if (!version || *version != 1 || !port || *port == 0 || *port > 65535) return {};

    auto connection = TcpSocket::connect_to(host, tcp_port, cancelled);
    if (!connection.ok()) return {};
    auto control = std::make_shared<TcpSocket>(std::move(connection.value()));
    if (track_socket) track_socket(control);
    auto body = http_json(control, "/udp", host);
    if (!body) {
        control->close();
        if (track_socket) track_socket({});
        return {};
    }
    auto id = json_string(*body, "session");
    auto token = json_string(*body, "token");
    const auto mode = json_string(*body, "audioMode");
    if (!id || !token || (expected_mode && mode && parse_audio_mode(*mode) != expected_mode)) {
        control->close();
        if (track_socket) track_socket({});
        return {};
    }
    auto client = std::unique_ptr<UdpAudioClient>(new UdpAudioClient(control, codec));
    client->registration_ = {'S', 'A', 'U', '1', 1, 2, 0, 0};
    if (!parse_hex(*id, std::span<std::uint8_t>(client->registration_).subspan(8, 8)) ||
        !parse_hex(*token, std::span<std::uint8_t>(client->registration_).subspan(16, 16))) {
        control->close();
        if (track_socket) track_socket({});
        return {};
    }
    for (std::size_t i = 8; i < 16; ++i) client->session_id_ = (client->session_id_ << 8U) | client->registration_[i];
    asio::error_code error;
    auto address = asio::ip::make_address(control->peer_address(), error);
    if (error || !address.is_v4()) {
        control->close();
        if (track_socket) track_socket({});
        return {};
    }
    client->socket_.open(asio::ip::udp::v4(), error);
    if (!error) client->socket_.connect({address, static_cast<std::uint16_t>(*port)}, error);
    if (!error) client->socket_.non_blocking(true, error);
    if (error) {
        client->close();
        if (track_socket) track_socket({});
        return {};
    }

    std::array<std::uint8_t, 1201> buffer {};
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (cancelled && cancelled()) {
            client->close();
            if (track_socket) track_socket({});
            return {};
        }
        if (!client->send_registration()) {
            client->close();
            if (track_socket) track_socket({});
            return {};
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
        while (std::chrono::steady_clock::now() < deadline) {
            if (cancelled && cancelled()) {
                client->close();
                if (track_socket) track_socket({});
                return {};
            }
            const auto size = client->socket_.receive(asio::buffer(buffer), 0, error);
            if (!error && client->is_ack({buffer.data(), size})) {
                client->last_received_ = client->last_heartbeat_ = std::chrono::steady_clock::now();
                client->last_audio_ = client->last_received_;
                if (size == 24) {
                    client->last_source_sequence_ = (static_cast<std::uint32_t>(buffer[16]) << 24U)
                        | (static_cast<std::uint32_t>(buffer[17]) << 16U)
                        | (static_cast<std::uint32_t>(buffer[18]) << 8U) | buffer[19];
                }
                return client;
            }
            if (error && error != asio::error::would_block && error != asio::error::try_again) return {};
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    client->close();
    if (track_socket) track_socket({});
    return {};
}

bool UdpAudioClient::send_registration()
{
    asio::error_code error;
    socket_.send(asio::buffer(registration_), 0, error);
    return !error;
}

bool UdpAudioClient::is_ack(std::span<const std::uint8_t> bytes) const
{
    return (bytes.size() == 16 || bytes.size() == 24) && std::equal(registration_.begin(), registration_.begin() + 5, bytes.begin())
        && bytes[5] == 3 && bytes[6] == 0 && bytes[7] == 0
        && std::equal(registration_.begin() + 8, registration_.begin() + 16, bytes.begin() + 8);
}

Result<std::optional<UdpAudioPacket>> UdpAudioClient::receive()
{
    using ResultType = Result<std::optional<UdpAudioPacket>>;
    const auto now = std::chrono::steady_clock::now();
    if (now - last_heartbeat_ >= std::chrono::milliseconds(500)) {
        const auto control = control_->receive_with_timeout(1, 1);
        if (control.ok() || control.error().code != ErrorCode::Timeout)
            return ResultType::failure(make_error(ErrorCode::NetworkError, "UDP control session ended."));
        if (!send_registration()) return ResultType::failure(make_error(ErrorCode::NetworkError, "UDP heartbeat failed."));
        last_heartbeat_ = now;
    }
    if (now - last_received_ >= std::chrono::milliseconds(1500))
        return ResultType::failure(make_error(ErrorCode::Timeout, "UDP audio session timed out."));
    std::array<std::uint8_t, UdpAudioProtocol::max_datagram_size + 1> bytes {};
    asio::error_code error;
    const auto size = socket_.receive(asio::buffer(bytes), 0, error);
    if (error == asio::error::would_block || error == asio::error::try_again) return ResultType::success(std::nullopt);
    if (error) return ResultType::failure(make_error(ErrorCode::NetworkError, "UDP receive failed: " + error.message()));
    if (is_ack({bytes.data(), size})) {
        last_received_ = now;
        if (size == 24) {
            const auto sequence = (static_cast<std::uint32_t>(bytes[16]) << 24U)
                | (static_cast<std::uint32_t>(bytes[17]) << 16U)
                | (static_cast<std::uint32_t>(bytes[18]) << 8U) | bytes[19];
            if (last_source_sequence_ && sequence != *last_source_sequence_) last_source_progress_ = now;
            last_source_sequence_ = sequence;
            if (last_source_progress_ != std::chrono::steady_clock::time_point {} &&
                now - last_source_progress_ <= std::chrono::milliseconds(750) &&
                now - last_audio_ >= std::chrono::milliseconds(1500))
                return ResultType::failure(make_error(ErrorCode::Timeout, "UDP audio stopped while the source is active."));
        }
        return ResultType::success(std::nullopt);
    }
    auto packet = UdpAudioProtocol::decode({bytes.data(), size});
    if (!packet.ok() || packet.value().session_id != session_id_) return ResultType::success(std::nullopt);
    if (packet.value().codec != codec_ ||
        (codec_ == StreamCodec::Opus && packet.value().frame_count != Defaults::opus_frame_size_samples)) {
        return ResultType::failure(make_error(ErrorCode::ProtocolError, "UDP audio format changed."));
    }
    last_received_ = now;
    last_audio_ = now;
    return ResultType::success(std::move(packet.value()));
}

void UdpAudioClient::close()
{
    asio::error_code ignored;
    socket_.close(ignored);
    if (control_) control_->close();
}

} // namespace shareaudio
