#include "network/PcmBroadcastServer.h"

#include "app/Logger.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <thread>

namespace shareaudio {
namespace {

std::span<const std::uint8_t> bytes_view(const std::string& value)
{
    return std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(value.data()), value.size());
}

StreamHeader header_for_mode(AudioMode mode)
{
    StreamHeader stream;
    stream.mode = mode;
    stream.codec = mode == AudioMode::Efficient ? StreamCodec::Opus : StreamCodec::PcmS16Le;
    stream.packet_size = mode == AudioMode::Efficient ? Defaults::max_opus_frame_bytes : static_cast<std::uint32_t>(packet_size_for_mode(mode));
    return stream;
}

} // namespace

struct PcmBroadcastServer::StreamClient {
    StreamClient(std::shared_ptr<TcpSocket> stream_socket, std::size_t queue_limit, std::uint32_t send_timeout_ms)
        : socket(std::move(stream_socket))
        , max_queue_size(queue_limit)
        , send_timeout_ms(send_timeout_ms)
    {
    }

    ~StreamClient()
    {
        stop();
    }

    StreamClient(const StreamClient&) = delete;
    StreamClient& operator=(const StreamClient&) = delete;

    void start()
    {
        worker = std::thread([this] {
            run();
        });
    }

    void stop()
    {
        {
            std::scoped_lock lock(mutex);
            stopping = true;
        }
        cv.notify_all();
        if (socket) {
            socket->close();
        }
        if (worker.joinable()) {
            worker.join();
        }
    }

    bool active() const
    {
        // Liveness is the atomic flag only: socket is set once at construction and
        // never reassigned, so reading or calling into it here would race with close().
        return running.load(std::memory_order_acquire);
    }

    [[nodiscard]] bool timed_out() const { return write_timed_out.load(std::memory_order_acquire); }

    bool enqueue(std::span<const std::uint8_t> packet, bool& dropped)
    {
        if (!active()) {
            return false;
        }

        {
            std::scoped_lock lock(mutex);
            if (stopping) {
                return false;
            }
            if (queue.size() >= max_queue_size) {
                queue.pop_front();
                dropped = true;
            }
            queue.emplace_back(packet.begin(), packet.end());
        }
        cv.notify_one();
        return true;
    }

    void run()
    {
        while (true) {
            std::vector<std::uint8_t> packet;
            {
                std::unique_lock lock(mutex);
                cv.wait(lock, [this] {
                    return stopping || !queue.empty();
                });
                if (stopping && queue.empty()) {
                    break;
                }
                packet = std::move(queue.front());
                queue.pop_front();
            }

            auto result = socket->send_all_with_timeout(packet, send_timeout_ms);
            if (!result.ok()) {
                if (result.error().code == ErrorCode::Timeout) write_timed_out = true;
                Logger::warning("Dropping PCM broadcast client: " + result.error().message);
                break;
            }
        }

        running = false;
        if (socket) {
            socket->close();
        }
    }

    std::shared_ptr<TcpSocket> socket;
    const std::size_t max_queue_size;
    const std::uint32_t send_timeout_ms;
    mutable std::mutex mutex;
    std::condition_variable cv;
    std::deque<std::vector<std::uint8_t>> queue;
    std::thread worker;
    bool stopping {};
    std::atomic_bool running { true };
    std::atomic_bool write_timed_out {};
};

std::string web_receiver_html()
{
    return R"HTML(<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>ShareAudioPC Web receiver</title>
  <style>
    :root { color-scheme: dark; }
    body {
      margin: 0;
      min-height: 100vh;
      display: grid;
      place-items: center;
      background: linear-gradient(180deg, #101826 0%, #080C14 100%);
      color: #FFFFFF;
      font-family: "Segoe UI", Arial, sans-serif;
    }
    main {
      position: relative;
      width: min(460px, calc(100vw - 32px));
      overflow: hidden;
      background: #111827;
      border: 1px solid #243148;
      border-radius: 8px;
      padding: 30px;
      box-sizing: border-box;
      box-shadow: 0 24px 70px rgba(0, 0, 0, 0.35);
    }
    main::before {
      content: "";
      position: absolute;
      inset: 0 0 auto;
      height: 3px;
      background: linear-gradient(90deg, #1DF09A, #00A3FF);
    }
    h1 {
      margin: 0 0 18px;
      color: #9FB0C8;
      font-size: 17px;
      font-weight: 600;
      line-height: 1.12;
    }
    h1::first-line {
      color: #FFFFFF;
      font-size: 34px;
      font-weight: 800;
    }
    p {
      line-height: 1.45;
      margin: 0;
    }
    .status {
      display: flex;
      align-items: center;
      gap: 9px;
      min-height: 22px;
      color: #BAC7DE;
      font-size: 14px;
    }
    .status::before {
      content: "";
      width: 8px;
      height: 8px;
      border-radius: 50%;
      background: #1DF09A;
      box-shadow: 0 0 16px rgba(29, 240, 154, 0.55);
    }
    .status.error::before {
      background: #FF6B6B;
      box-shadow: 0 0 16px rgba(255, 107, 107, 0.45);
    }
    button {
      margin-top: 22px;
      width: 100%;
      border: 0;
      border-radius: 6px;
      padding: 13px 16px;
      font-weight: 700;
      font-size: 16px;
      color: #0B101D;
      background: linear-gradient(90deg, #1DF09A, #00A3FF);
      cursor: pointer;
    }
    button:disabled {
      cursor: default;
      opacity: 0.65;
    }
    button.disconnect {
      color: #FFFFFF;
      background: #D83B3B;
    }
    dl {
      display: grid;
      grid-template-columns: max-content 1fr;
      gap: 8px 14px;
      margin: 18px 0 0;
      padding: 14px;
      background: #0C1220;
      border: 1px solid #1E293B;
      border-radius: 8px;
      color: #BAC7DE;
    }
    dt { color: #7F8EA8; }
    dd { margin: 0; color: #FFFFFF; }
    .error { color: #FF6B6B; }
  </style>
</head>
<body>
  <main>
    <h1>ShareAudioPC<br>Web receiver</h1>
    <p id="status" class="status">Ready to connect.</p>
    <button id="connectButton">Connect Audio</button>
    <dl>
      <dt>Mode</dt><dd id="mode">-</dd>
      <dt>Chunk</dt><dd id="chunk">-</dd>
      <dt>Buffer</dt><dd id="buffer">-</dd>
      <dt>Dropped</dt><dd id="dropped">0</dd>
    </dl>
  </main>
  <script>
    const connectButton = document.getElementById('connectButton');
    const statusText = document.getElementById('status');
    const modeText = document.getElementById('mode');
    const chunkText = document.getElementById('chunk');
    const bufferText = document.getElementById('buffer');
    const droppedText = document.getElementById('dropped');

    const audioBytesPerSecond = 48000 * 2 * 2;
    const profiles = {
      fast: {
        renderBlockBytes: 2048,
        initialTarget: 0.040,
        minTarget: 0.025,
        maxTarget: 0.120,
        maxAhead: 0.180,
        underrunStep: 0.015
      },
      balanced: {
        renderBlockBytes: 4096,
        initialTarget: 0.080,
        minTarget: 0.045,
        maxTarget: 0.220,
        maxAhead: 0.320,
        underrunStep: 0.020
      }
    };

    let audioContext = null;
    let profile = profiles.balanced;
    let streamPacketSize = 2048;
    let nextPlayTime = 0;
    let currentTarget = profile.initialTarget;
    let droppedPackets = 0;
    let abortController = null;
    let isConnected = false;
    let disconnectRequested = false;
    const scheduledSources = new Set();
    let playbackPrimed = false;
    let lastInstabilityTime = 0;
    let lastTargetTrimTime = 0;

    function setStatus(message, isError = false) {
      statusText.textContent = message;
      statusText.className = isError ? 'status error' : 'status';
    }

    function bytesToSeconds(bytes) {
      return bytes / audioBytesPerSecond;
    }

    function formatMs(seconds) {
      return Math.round(seconds * 1000) + ' ms';
    }

    function prebufferBytes() {
      const targetBytes = Math.ceil(currentTarget * audioBytesPerSecond);
      return Math.max(profile.renderBlockBytes, Math.ceil(targetBytes / profile.renderBlockBytes) * profile.renderBlockBytes);
    }

    function updateBufferMetric(pendingBytes = 0) {
      const queuedSeconds = audioContext && playbackPrimed ? Math.max(0, nextPlayTime - audioContext.currentTime) : 0;
      const pendingSeconds = bytesToSeconds(pendingBytes);
      bufferText.textContent = formatMs(currentTarget) + ' target / ' + formatMs(queuedSeconds + pendingSeconds) + ' buffered';
    }

    function setConnected(connected) {
      isConnected = connected;
      connectButton.disabled = false;
      connectButton.textContent = connected ? 'Disconnect' : 'Connect Audio';
      connectButton.classList.toggle('disconnect', connected);
    }

    function disconnectAudio() {
      disconnectRequested = true;
      if (abortController) {
        abortController.abort();
      }
      setStatus('Disconnecting...');
    }

    function clearPlayback() {
      for (const source of scheduledSources) {
        try { source.stop(); } catch (_) {}
      }
      scheduledSources.clear();
      playbackPrimed = false;
      nextPlayTime = 0;
    }

    function appendBytes(left, right) {
      const merged = new Uint8Array(left.length + right.length);
      merged.set(left, 0);
      merged.set(right, left.length);
      return merged;
    }

    function configureMode(info) {
      if (info.codec !== 'pcm') {
        throw new Error('This web receiver supports only Fast and Balanced PCM. Select Fast or Balanced on the transmitter.');
      }
      if (info.sampleRate !== 48000 || info.channels !== 2) {
        throw new Error('Unsupported PCM format. Expected 48 kHz stereo.');
      }

      streamPacketSize = Number(info.chunkSize);
      if (streamPacketSize === 1024) {
        profile = profiles.fast;
        modeText.textContent = 'fast';
      } else if (streamPacketSize === 2048) {
        profile = profiles.balanced;
        modeText.textContent = 'balanced';
      } else {
        throw new Error('Unsupported PCM chunk size: ' + streamPacketSize);
      }

      currentTarget = profile.initialTarget;
      playbackPrimed = false;
      nextPlayTime = 0;
      chunkText.textContent = streamPacketSize + ' B stream / ' + profile.renderBlockBytes + ' B render';
      updateBufferMetric();
    }

    function markInstability(now) {
      lastInstabilityTime = now;
      lastTargetTrimTime = now;
    }

    function handleUnderrun(now) {
      markInstability(now);
      currentTarget = Math.min(profile.maxTarget, currentTarget + profile.underrunStep);
      nextPlayTime = now + currentTarget;
    }

    function maybeAdaptTarget(now) {
      if (now - lastInstabilityTime >= 10.0 && now - lastTargetTrimTime >= 10.0 && currentTarget > profile.minTarget) {
        currentTarget = Math.max(profile.minTarget, currentTarget - 0.005);
        lastTargetTrimTime = now;
      }
    }

    function schedulePacket(packet) {
      const now = audioContext.currentTime;
      if (nextPlayTime < now) {
        handleUnderrun(now);
      }

      if (nextPlayTime - now > profile.maxAhead) {
        droppedPackets += 1;
        droppedText.textContent = String(droppedPackets);
        markInstability(now);
        updateBufferMetric();
        return;
      }

      maybeAdaptTarget(now);

      const frameBytes = 4;
      const frameCount = packet.length / frameBytes;
      const audioBuffer = audioContext.createBuffer(2, frameCount, 48000);
      const left = audioBuffer.getChannelData(0);
      const right = audioBuffer.getChannelData(1);
      const view = new DataView(packet.buffer, packet.byteOffset, packet.byteLength);

      for (let i = 0; i < frameCount; ++i) {
        left[i] = view.getInt16(i * 4, true) / 32768.0;
        right[i] = view.getInt16(i * 4 + 2, true) / 32768.0;
      }

      const source = audioContext.createBufferSource();
      source.buffer = audioBuffer;
      source.connect(audioContext.destination);
      scheduledSources.add(source);
      source.onended = () => scheduledSources.delete(source);
      source.start(nextPlayTime);
      nextPlayTime += audioBuffer.duration;
      updateBufferMetric();
    }

    async function connectAudio() {
      droppedPackets = 0;
      droppedText.textContent = '0';
      bufferText.textContent = '-';
      playbackPrimed = false;
      setStatus('Loading stream metadata...');

      const infoResponse = await fetch('/info', { cache: 'no-store', signal: abortController.signal });
      if (!infoResponse.ok) {
        throw new Error('Unable to load /info: HTTP ' + infoResponse.status);
      }
      const info = await infoResponse.json();
      configureMode(info);

      setStatus('Opening PCM stream...');
      const streamResponse = await fetch('/stream', { cache: 'no-store', signal: abortController.signal });
      if (!streamResponse.ok || !streamResponse.body) {
        throw new Error('Unable to open /stream: HTTP ' + streamResponse.status);
      }
      const streamMode = streamResponse.headers.get('X-Audio-Mode');
      if (streamMode && streamMode !== modeText.textContent) {
        await streamResponse.body.cancel();
        throw new Error('Audio mode changed.');
      }

      const reader = streamResponse.body.getReader();
      let buffer = new Uint8Array(0);
      nextPlayTime = 0;
      lastInstabilityTime = audioContext.currentTime;
      lastTargetTrimTime = audioContext.currentTime;
      setStatus('Buffering PCM audio...');
      while (true) {
        const result = await reader.read();
        if (result.done) {
          throw new Error('Stream closed.');
        }
        buffer = appendBytes(buffer, result.value);
        while (buffer.length >= profile.renderBlockBytes) {
          if (!playbackPrimed) {
            if (buffer.length < prebufferBytes()) {
              updateBufferMetric(buffer.length);
              break;
            }
            nextPlayTime = audioContext.currentTime + Math.min(0.015, currentTarget * 0.25);
            playbackPrimed = true;
            setStatus('Streaming PCM audio.');
          }

          const packet = buffer.slice(0, profile.renderBlockBytes);
          buffer = buffer.slice(profile.renderBlockBytes);
          schedulePacket(packet);
        }
        updateBufferMetric(buffer.length);
      }
    }

    connectButton.addEventListener('click', async () => {
      if (isConnected) {
        disconnectAudio();
        return;
      }
      disconnectRequested = false;
      abortController = new AbortController();
      setConnected(true);
      try {
        audioContext = new (window.AudioContext || window.webkitAudioContext)({ sampleRate: 48000 });
        await audioContext.resume();
        while (!disconnectRequested) {
          try {
            await connectAudio();
          } catch (error) {
            clearPlayback();
            if (disconnectRequested) break;
            setStatus('Reconnecting: ' + error.message);
            await new Promise(resolve => setTimeout(resolve, 250));
          }
        }
      } catch (error) {
        setStatus(error.message, true);
      } finally {
        clearPlayback();
        abortController = null;
        if (audioContext) {
          audioContext.close().catch(() => {});
          audioContext = null;
        }
        if (disconnectRequested) setStatus('Disconnected.');
        setConnected(false);
      }
    });
  </script>
</body>
</html>)HTML";
}

Result<void> PcmBroadcastServer::start(std::uint16_t port, AudioMode mode)
{
    return start(port, header_for_mode(mode));
}

Result<void> PcmBroadcastServer::start(std::uint16_t port, const StreamHeader& header)
{
    active_header_ = header;
    auto encoded_header = ProtocolWriter::make_stream_header(header);
    if (!encoded_header.ok()) {
        return Result<void>::failure(encoded_header.error());
    }
    stream_header_ = encoded_header.value();
    stopping_ = false;
    port_ = port;
    (void)udp_.start(port);

    auto started = server_.start(port, [this](std::shared_ptr<TcpSocket> client) {
        auto preview = client->receive_with_timeout(4, 150);
        bool is_http = false;
        StreamHeader header;
        std::array<std::uint8_t, ProtocolWriter::stream_header_size> encoded;
        std::uint64_t generation;
        {
            std::scoped_lock lock(mutex_);
            header = active_header_;
            encoded = stream_header_;
            generation = generation_;
        }

        if (preview.ok()) {
            const auto& bytes = preview.value();
            if (bytes.size() == 4 && bytes[0] == 'G' && bytes[1] == 'E' && bytes[2] == 'T' && bytes[3] == ' ') {
                is_http = true;
            }
        }

        if (is_http) {
            std::string request_headers = "GET ";
            bool found_separator = false;
            while (client->valid() && request_headers.size() < 4096) {
                auto chunk = client->receive_with_timeout(1, 1000);
                if (!chunk.ok() || chunk.value().empty()) {
                    break;
                }
                request_headers.push_back(static_cast<char>(chunk.value()[0]));
                if (request_headers.size() >= 4 && request_headers.substr(request_headers.size() - 4) == "\r\n\r\n") {
                    found_separator = true;
                    break;
                }
            }

            if (!found_separator) {
                client->close();
                return;
            }

            std::string path = "/";
            auto space1 = request_headers.find(' ');
            if (space1 != std::string::npos) {
                auto space2 = request_headers.find(' ', space1 + 1);
                if (space2 != std::string::npos) {
                    path = request_headers.substr(space1 + 1, space2 - (space1 + 1));
                }
            }

            if (path == "/info") {
                std::string codec_str = (header.codec == StreamCodec::Opus) ? "opus" : "pcm";
                std::size_t clients_count = 0;
                {
                    std::scoped_lock lock(mutex_);
                    clients_count = active_client_count_locked() + udp_controls_.size();
                }

                std::string json = "{\n"
                    "  \"status\": \"streaming\",\n"
                    "  \"connectedClients\": " + std::to_string(clients_count) + ",\n"
                    "  \"sampleRate\": " + std::to_string(header.sample_rate) + ",\n"
                    "  \"channels\": " + std::to_string(header.channels) + ",\n"
                    "  \"codec\": \"" + codec_str + "\",\n"
                    "  \"audioMode\": \"" + to_string(header.mode) + "\",\n"
                    "  \"bitrate\": 128000,\n"
                    "  \"chunkSize\": " + std::to_string(header.packet_size) +
                    (udp_.running() ? ",\n  \"udp\": {\"version\": 1, \"port\": " + std::to_string(port_) + "}\n" : "\n") +
                    "}\n";

                std::string response = "HTTP/1.1 200 OK\r\n"
                    "Content-Type: application/json\r\n"
                    "Connection: close\r\n"
                    "Content-Length: " + std::to_string(json.size()) + "\r\n"
                    "\r\n" + json;

                (void)client->send_all(bytes_view(response));
                client->close();
                return;
            }
            else if (path == "/udp") {
                std::optional<UdpSessionCredentials> credentials;
                {
                    std::scoped_lock lock(mutex_);
                    if (!stopping_ && generation == generation_) {
                        credentials = udp_.add_session(client->peer_address());
                        if (credentials) udp_controls_.push_back(client);
                    }
                }
                if (!credentials) {
                    (void)client->send_all(bytes_view("HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"));
                    client->close();
                    return;
                }
                const std::string body = "{\"session\":\"" + credentials->id_hex() +
                    "\",\"token\":\"" + credentials->token_hex() + "\",\"audioMode\":\"" + to_string(header.mode) + "\"}";
                const std::string response = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                    "Connection: keep-alive\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
                if (client->send_all(bytes_view(response)).ok()) {
                    while (!stopping_ && udp_.session_alive(credentials->id)) {
                        auto byte = client->receive_with_timeout(1, 500);
                        if (byte.ok() || byte.error().code != ErrorCode::Timeout) break;
                    }
                }
                client->close();
                udp_.remove_session(credentials->id);
                {
                    std::scoped_lock lock(mutex_);
                    std::erase(udp_controls_, client);
                }
                return;
            }
            else if (path == "/stream") {
                std::string response = "HTTP/1.1 200 OK\r\n"
                    "Content-Type: application/octet-stream\r\n"
                    "Connection: keep-alive\r\n"
                    "Cache-Control: no-cache, no-store, must-revalidate\r\n"
                    "Pragma: no-cache\r\n"
                    "X-Audio-Mode: " + to_string(header.mode) + "\r\n\r\n";

                auto sent_headers = client->send_all(bytes_view(response));
                if (!sent_headers.ok()) {
                    client->close();
                    return;
                }
            }
            else {
                const std::string html = web_receiver_html();

                std::string response = "HTTP/1.1 200 OK\r\n"
                    "Content-Type: text/html\r\n"
                    "Connection: close\r\n"
                    "Content-Length: " + std::to_string(html.size()) + "\r\n"
                    "\r\n" + html;

                (void)client->send_all(bytes_view(response));
                client->close();
                return;
            }
        }
        else {
            auto sent_header = client->send_all(encoded);
            if (!sent_header.ok()) {
                Logger::warning("Dropping PCM broadcast client before registration: " + sent_header.error().message);
                client->close();
                std::scoped_lock lock(mutex_);
                ++stats_.dropped_clients;
                return;
            }
        }

        register_stream_client(std::move(client), generation);
        Logger::info("PCM broadcast client connected.");
    });
    if (!started.ok()) udp_.stop();
    return started;
}

Result<void> PcmBroadcastServer::set_audio_mode(AudioMode mode)
{
    const auto header = header_for_mode(mode);
    auto encoded = ProtocolWriter::make_stream_header(header);
    if (!encoded.ok()) return Result<void>::failure(encoded.error());
    std::vector<std::shared_ptr<StreamClient>> clients;
    {
        std::scoped_lock lock(mutex_);
        if (active_header_.mode == mode) return Result<void>::success();
        ++generation_;
        active_header_ = header;
        stream_header_ = encoded.value();
        udp_.clear_sessions();
        for (auto& control : udp_controls_) control->close();
        udp_controls_.clear();
        clients = std::move(clients_);
        clients_.clear();
        stats_.connected_clients = 0;
    }
    for (auto& client : clients) client->stop();
    return Result<void>::success();
}

void PcmBroadcastServer::stop()
{
    stopping_ = true;
    {
        std::scoped_lock lock(mutex_);
        for (auto& control : udp_controls_) control->close();
    }
    server_.stop();
    udp_.stop();

    std::vector<std::shared_ptr<StreamClient>> clients;
    {
        std::scoped_lock lock(mutex_);
        clients = std::move(clients_);
        clients_.clear();
        stats_.connected_clients = 0;
    }

    for (auto& client : clients) {
        if (client) {
            client->stop();
        }
    }
}

void PcmBroadcastServer::broadcast(std::span<const std::uint8_t> packet)
{
    std::scoped_lock lock(mutex_);
    if (active_header_.codec == StreamCodec::Opus &&
        packet.size() > UdpAudioProtocol::max_datagram_size - UdpAudioProtocol::header_size + 2) {
        for (auto& control : udp_controls_) control->close();
    }
    const auto udp_stats = udp_.broadcast(active_header_.codec, packet);
    stats_.bytes_sent += udp_stats.bytes_sent;
    stats_.dropped_packets += udp_stats.dropped_packets;
    auto remove_from = std::remove_if(clients_.begin(), clients_.end(), [&](const std::shared_ptr<StreamClient>& client) {
        if (!client || !client->active()) {
            if (client && client->timed_out()) ++stats_.stream_write_timeouts;
            ++stats_.dropped_clients;
            return true;
        }

        bool dropped = false;
        if (client->enqueue(packet, dropped)) {
            stats_.bytes_sent += packet.size();
            if (dropped) ++stats_.dropped_packets;
        }
        return false;
    });

    clients_.erase(remove_from, clients_.end());
    stats_.connected_clients = active_client_count_locked() + udp_controls_.size();
}

BroadcastStats PcmBroadcastServer::stats() const
{
    std::scoped_lock lock(mutex_);
    BroadcastStats result = stats_;
    result.connected_clients = active_client_count_locked() + udp_controls_.size();
    for (const auto& client : clients_) {
        if (client && client->timed_out()) ++result.stream_write_timeouts;
    }
    return result;
}

bool PcmBroadcastServer::running() const
{
    return server_.running();
}

void PcmBroadcastServer::register_stream_client(std::shared_ptr<TcpSocket> client, std::uint64_t generation)
{
    std::scoped_lock lock(mutex_);
    if (stopping_ || generation != generation_) {
        client->close();
        return;
    }
    const auto mode = active_header_.mode;
    const std::size_t queue_limit = mode == AudioMode::Fast ? 4 : (mode == AudioMode::Balanced ? 2 : 1);
    const std::uint32_t send_timeout_ms = mode == AudioMode::Fast ? 100 : mode == AudioMode::Balanced ? 150 : 200;
    const std::size_t send_buffer_bytes = mode == AudioMode::Efficient ? 1024 : 4096;
    auto send_buffer = client->set_send_buffer_size(send_buffer_bytes);
    if (!send_buffer.ok()) Logger::warning("Unable to limit TCP stream send buffer: " + send_buffer.error().message);
    auto stream_client = std::make_shared<StreamClient>(std::move(client), queue_limit, send_timeout_ms);
    stream_client->start();

    clients_.push_back(std::move(stream_client));
    stats_.connected_clients = active_client_count_locked();
}

std::size_t PcmBroadcastServer::active_client_count_locked() const
{
    return static_cast<std::size_t>(std::count_if(clients_.begin(), clients_.end(), [](const auto& client) {
        return client && client->active();
    }));
}

} // namespace shareaudio
