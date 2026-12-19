#include "network/UdpAudioServer.h"

#include <algorithm>
#include <array>
#include <iomanip>
#include <sstream>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <fstream>
#endif

namespace shareaudio {
namespace {

bool random_bytes(std::span<std::uint8_t> bytes)
{
#ifdef _WIN32
    return BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()),
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
    std::ifstream random("/dev/urandom", std::ios::binary);
    return static_cast<bool>(random.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())));
#endif
}

std::string hex_bytes(std::span<const std::uint8_t> bytes)
{
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (const auto byte : bytes) out << std::setw(2) << static_cast<unsigned>(byte);
    return out.str();
}

std::array<std::uint8_t, 8> id_bytes(std::uint64_t id)
{
    std::array<std::uint8_t, 8> result {};
    for (std::size_t i = 0; i < result.size(); ++i) result[i] = static_cast<std::uint8_t>(id >> (56U - i * 8U));
    return result;
}

} // namespace

std::string UdpSessionCredentials::id_hex() const { return hex_bytes(id_bytes(id)); }
std::string UdpSessionCredentials::token_hex() const { return hex_bytes(token); }

UdpAudioServer::~UdpAudioServer() { stop(); }

bool UdpAudioServer::start(std::uint16_t port)
{
    asio::error_code error;
    socket_.open(asio::ip::udp::v4(), error);
    if (error) return false;
    socket_.bind({asio::ip::udp::v4(), port}, error);
    if (!error) socket_.non_blocking(true, error);
    if (error) {
        socket_.close();
        return false;
    }
    running_ = true;
    worker_ = std::thread([this] { receive_loop(); });
    return true;
}

void UdpAudioServer::stop()
{
    running_ = false;
    if (worker_.joinable()) worker_.join();
    std::scoped_lock lock(mutex_);
    asio::error_code ignored;
    socket_.close(ignored);
    sessions_.clear();
    sequence_ = 0;
    timestamp_ = 0;
}

std::optional<UdpSessionCredentials> UdpAudioServer::add_session(const std::string& peer_address)
{
    asio::error_code error;
    auto address = asio::ip::make_address(peer_address, error);
    if (error || !address.is_v4()) return std::nullopt;
    std::array<std::uint8_t, 24> random {};
    if (!random_bytes(random)) return std::nullopt;
    UdpSessionCredentials credentials;
    for (std::size_t i = 0; i < 8; ++i) credentials.id = (credentials.id << 8U) | random[i];
    std::copy(random.begin() + 8, random.end(), credentials.token.begin());
    std::scoped_lock lock(mutex_);
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(sessions_, [now](const auto& entry) {
        const auto& session = entry.second;
        return now - (session.endpoint ? session.last_seen : session.created) > std::chrono::seconds(2);
    });
    if (!running_ || sessions_.size() >= 64 || sessions_.contains(credentials.id)) return std::nullopt;
    sessions_.emplace(credentials.id, Session { credentials, address, std::nullopt, now, {} });
    return credentials;
}

void UdpAudioServer::remove_session(std::uint64_t id)
{
    std::scoped_lock lock(mutex_);
    sessions_.erase(id);
}

void UdpAudioServer::clear_sessions()
{
    std::scoped_lock lock(mutex_);
    sessions_.clear();
}

bool UdpAudioServer::session_alive(std::uint64_t id)
{
    std::scoped_lock lock(mutex_);
    const auto found = sessions_.find(id);
    if (found == sessions_.end()) return false;
    const auto reference = found->second.endpoint ? found->second.last_seen : found->second.created;
    if (std::chrono::steady_clock::now() - reference <= std::chrono::seconds(2)) return true;
    sessions_.erase(found);
    return false;
}

void UdpAudioServer::receive_loop()
{
    std::array<std::uint8_t, 1200> buffer {};
    while (running_) {
        asio::ip::udp::endpoint peer;
        asio::error_code error;
        std::size_t count;
        {
            std::scoped_lock lock(mutex_);
            const auto now = std::chrono::steady_clock::now();
            std::erase_if(sessions_, [now](const auto& entry) {
                const auto& session = entry.second;
                return now - (session.endpoint ? session.last_seen : session.created) > std::chrono::seconds(2);
            });
            count = socket_.receive_from(asio::buffer(buffer), peer, 0, error);
            if (!error && count == 32 && buffer[0] == 'S' && buffer[1] == 'A' && buffer[2] == 'U'
                && buffer[3] == '1' && buffer[4] == 1 && buffer[5] == 2 && buffer[6] == 0 && buffer[7] == 0) {
                std::uint64_t id = 0;
                for (std::size_t i = 8; i < 16; ++i) id = (id << 8U) | buffer[i];
                auto found = sessions_.find(id);
                if (found != sessions_.end() && found->second.peer_address == peer.address()
                    && (!found->second.endpoint || *found->second.endpoint == peer)) {
                    unsigned difference = 0;
                    for (std::size_t i = 0; i < 16; ++i) difference |= buffer[16 + i] ^ found->second.credentials.token[i];
                    if (difference == 0) {
                        found->second.endpoint = peer;
                        found->second.last_seen = std::chrono::steady_clock::now();
                        buffer[5] = 3;
                        for (std::size_t i = 0; i < 4; ++i) {
                            buffer[16 + i] = static_cast<std::uint8_t>(sequence_ >> (24U - i * 8U));
                            buffer[20 + i] = static_cast<std::uint8_t>(timestamp_ >> (24U - i * 8U));
                        }
                        socket_.send_to(asio::buffer(buffer.data(), 24), peer, 0, error);
                    }
                }
            }
        }
        if (error == asio::error::would_block || error == asio::error::try_again) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        } else if (error && running_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
}

UdpBroadcastResult UdpAudioServer::send_audio(StreamCodec codec, std::span<const std::uint8_t> payload, std::uint16_t frames)
{
    const auto now = std::chrono::steady_clock::now();
    UdpAudioPacket packet { codec, 0, sequence_++, timestamp_, frames, {payload.begin(), payload.end()} };
    timestamp_ += frames;
    UdpBroadcastResult result;
    for (const auto& [id, session] : sessions_) {
        if (!session.endpoint || now - session.last_seen > std::chrono::seconds(2)) continue;
        packet.session_id = id;
        auto encoded = UdpAudioProtocol::encode(packet);
        if (!encoded.ok()) {
            ++result.dropped_packets;
            continue;
        }
        asio::error_code error;
        socket_.send_to(asio::buffer(encoded.value()), *session.endpoint, 0, error);
        if (!error) result.bytes_sent += payload.size();
        else ++result.dropped_packets;
    }
    return result;
}

UdpBroadcastResult UdpAudioServer::broadcast(StreamCodec codec, std::span<const std::uint8_t> packet)
{
    if (!running_) return {};
    std::scoped_lock lock(mutex_);
    UdpBroadcastResult total;
    const auto accumulate = [&total](UdpBroadcastResult result) {
        total.bytes_sent += result.bytes_sent;
        total.dropped_packets += result.dropped_packets;
    };
    if (codec == StreamCodec::Opus) {
        if (packet.size() > 2) accumulate(send_audio(codec, packet.subspan(2), Defaults::opus_frame_size_samples));
    } else {
        for (std::size_t offset = 0; offset < packet.size(); offset += 1024) {
            auto part = packet.subspan(offset, std::min<std::size_t>(1024, packet.size() - offset));
            if (!part.empty() && part.size() % 4 == 0)
                accumulate(send_audio(codec, part, static_cast<std::uint16_t>(part.size() / 4)));
        }
    }
    return total;
}

} // namespace shareaudio
