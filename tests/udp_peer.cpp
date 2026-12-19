#include "network/PcmBroadcastServer.h"
#include "app/SessionController.h"
#include "network/UdpAudioClient.h"
#include "network/TcpSocket.h"
#include "protocol/Protocol.h"

#include <atomic>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

int main(int argc, char** argv)
{
    if (argc != 4) return 2;
    unsigned parsed_port {};
    const std::string port_text(argv[2]);
    const auto parsed = std::from_chars(port_text.data(), port_text.data() + port_text.size(), parsed_port);
    if (parsed.ec != std::errc() || parsed.ptr != port_text.data() + port_text.size() ||
        parsed_port == 0 || parsed_port > 65535) return 2;
    const auto port = static_cast<std::uint16_t>(parsed_port);
    const std::string mode(argv[3]);
    shareaudio::AudioMode audio_mode;
    if (mode == "fast") audio_mode = shareaudio::AudioMode::Fast;
    else if (mode == "balanced") audio_mode = shareaudio::AudioMode::Balanced;
    else if (mode == "efficient") audio_mode = shareaudio::AudioMode::Efficient;
    else return 2;
    const bool opus = audio_mode == shareaudio::AudioMode::Efficient;
    const std::string role(argv[1]);
    if (role == "live-server" || role == "live-client") {
        shareaudio::AppConfig config;
        config.transmitter.network.port = port;
        config.receiver.port = port;
        shareaudio::SessionControllerOptions options;
        options.backend = shareaudio::SessionAudioBackend::Fake;
        options.allow_self_connection = true;
        options.recent_devices_path = std::filesystem::temp_directory_path() / "shareaudio-live-cross-platform-test.json";
        shareaudio::SessionController session(config, options);
        const bool sending = role == "live-server";
        const auto started = sending ? session.start_sharing(audio_mode) : session.start_listening("127.0.0.1");
        if (!started.ok()) return 13;
        std::cout << "READY" << std::endl;
        std::string command;
        while (std::getline(std::cin, command) && command != "stop") {
            const auto requested = shareaudio::parse_audio_mode(command);
            if (!requested) return 14;
            if (sending) {
                if (!session.set_audio_mode(*requested).ok()) return 15;
            } else {
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
                bool resumed = false;
                while (std::chrono::steady_clock::now() < deadline) {
                    const auto status = session.status_snapshot();
                    if (status.mode == shareaudio::SessionMode::Idle) return 16;
                    if (status.receiver_listening && status.detected_mode == *requested && status.bytes_played > 0) {
                        resumed = true;
                        break;
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
                if (!resumed) return 17;
            }
            std::cout << "MODE " << command << std::endl;
        }
        session.stop();
        return 0;
    }
    if (std::string(argv[1]) == "server") {
        shareaudio::PcmBroadcastServer server;
        if (!server.start(port, audio_mode).ok()) return 3;
        std::atomic_bool running { true };
        std::thread sender([&] {
            std::vector<std::uint8_t> audio(opus ? 102 : mode == "balanced" ? 2048 : 1024, 42);
            if (opus) audio[0] = 0, audio[1] = 100;
            while (running) {
                server.broadcast(audio);
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        });
        std::cout << "READY" << std::endl;
        std::string stop;
        std::getline(std::cin, stop);
        running = false;
        sender.join();
        server.stop();
        return 0;
    }
    if (std::string(argv[1]) == "client") {
        auto client = shareaudio::UdpAudioClient::connect("127.0.0.1", port,
            opus ? shareaudio::StreamCodec::Opus : shareaudio::StreamCodec::PcmS16Le);
        if (!client) return 4;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (std::chrono::steady_clock::now() < deadline) {
            auto result = client->receive();
            if (!result.ok()) return 5;
            if (result.value()) {
                const auto& packet = *result.value();
                const auto& payload = packet.payload;
                if (payload.size() != (opus ? 100U : 1024U) || payload.front() != 42 || payload.back() != 42 ||
                    packet.frame_count != (opus ? 960 : 256)) return 6;
                std::cout << "RECEIVED" << std::endl;
                return 0;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return 7;
    }
    if (std::string(argv[1]) == "tcp-client") {
        auto socket = shareaudio::TcpSocket::connect_to("127.0.0.1", port);
        if (!socket.ok()) return 8;
        auto header_bytes = socket.value().receive_with_timeout(shareaudio::ProtocolWriter::stream_header_size, 3000);
        if (!header_bytes.ok()) return 9;
        auto header = shareaudio::ProtocolReader::parse_stream_header(header_bytes.value());
        if (!header.ok() || header.value().mode != audio_mode) return 10;
        const std::size_t expected_size = opus ? 102U : mode == "balanced" ? 2048U : 1024U;
        auto audio = socket.value().receive_with_timeout(expected_size, 3000);
        if (!audio.ok() || audio.value().size() != expected_size) return 11;
        const auto& payload = audio.value();
        const bool matches = opus
            ? payload[0] == 0 && payload[1] == 100
                && std::all_of(payload.begin() + 2, payload.end(), [](std::uint8_t byte) { return byte == 42; })
            : std::all_of(payload.begin(), payload.end(), [](std::uint8_t byte) { return byte == 42; });
        if (!matches) return 12;
        std::cout << "RECEIVED" << std::endl;
        return 0;
    }
    return 2;
}
