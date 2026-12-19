#include "network/TcpSocket.h"

#include "app/Logger.h"

#include <chrono>
#include <limits>
#include <string>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <cerrno>
#include <sys/select.h>
#include <sys/socket.h>
#endif

namespace shareaudio {
namespace {

std::string asio_error_message(const std::string& context, const asio::error_code& error)
{
    return context + " failed: " + error.message();
}

} // namespace

TcpSocket::TcpSocket()
    : io_(std::make_shared<asio::io_context>())
    , socket_(std::make_shared<Tcp::socket>(*io_))
{
}

TcpSocket::TcpSocket(std::shared_ptr<asio::io_context> io, std::shared_ptr<Tcp::socket> socket)
    : io_(std::move(io))
    , socket_(std::move(socket))
{
}

TcpSocket::TcpSocket(TcpSocket&& other) noexcept
    : io_(std::move(other.io_))
    , socket_(std::move(other.socket_))
{
}

TcpSocket& TcpSocket::operator=(TcpSocket&& other) noexcept
{
    if (this != &other) {
        close();
        io_ = std::move(other.io_);
        socket_ = std::move(other.socket_);
    }
    return *this;
}

TcpSocket::~TcpSocket()
{
    close();
}

Result<TcpSocket> TcpSocket::connect_to(const std::string& host, std::uint16_t port,
    std::function<bool()> cancelled)
{
    if (cancelled && cancelled()) {
        return Result<TcpSocket>::failure(make_error(ErrorCode::NetworkError, "Connection cancelled."));
    }
    auto io = std::make_shared<asio::io_context>();
    auto socket = std::make_shared<Tcp::socket>(*io);
    asio::error_code error;
    Tcp::resolver resolver(*io);
    Tcp::resolver::results_type endpoints;
    bool resolved = false;
    resolver.async_resolve(host, std::to_string(port), [&](const asio::error_code& result_error,
        Tcp::resolver::results_type result) {
        error = result_error;
        endpoints = std::move(result);
        resolved = true;
    });
    while (!resolved) {
        io->poll();
        if (cancelled && cancelled()) {
            resolver.cancel();
            io->restart();
            return Result<TcpSocket>::failure(make_error(ErrorCode::NetworkError, "Connection cancelled."));
        }
        if (!resolved) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (error) return Result<TcpSocket>::failure(make_error(ErrorCode::NetworkError, asio_error_message("resolve", error)));
    if (cancelled && cancelled()) return Result<TcpSocket>::failure(make_error(ErrorCode::NetworkError, "Connection cancelled."));

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    bool connected = false;
    for (const auto& endpoint : endpoints) {
        socket->open(endpoint.endpoint().protocol(), error);
        if (error) continue;
        socket->non_blocking(true, error);
        if (error) {
            socket->close();
            continue;
        }
        socket->connect(endpoint.endpoint(), error);
        if (!error) {
            connected = true;
            break;
        }
        if (error != asio::error::would_block && error != asio::error::in_progress && error != asio::error::try_again) {
            socket->close();
            continue;
        }

        while (std::chrono::steady_clock::now() < deadline) {
            if (cancelled && cancelled()) {
                socket->close();
                return Result<TcpSocket>::failure(make_error(ErrorCode::NetworkError, "Connection cancelled."));
            }
            fd_set write_set;
            fd_set error_set;
            FD_ZERO(&write_set);
            FD_ZERO(&error_set);
            const auto native = socket->native_handle();
            FD_SET(native, &write_set);
            FD_SET(native, &error_set);
            timeval wait { 0, 25000 };
#ifdef _WIN32
            const int ready = ::select(0, nullptr, &write_set, &error_set, &wait);
            constexpr int select_error = SOCKET_ERROR;
#else
            const int ready = ::select(native + 1, nullptr, &write_set, &error_set, &wait);
            constexpr int select_error = -1;
#endif
            if (ready == 0) continue;
            if (ready == select_error) {
#ifdef _WIN32
                error = asio::error_code(WSAGetLastError(), asio::error::get_system_category());
#else
                error = asio::error_code(errno, asio::error::get_system_category());
#endif
                break;
            }
            int socket_error = 0;
#ifdef _WIN32
            int error_size = sizeof(socket_error);
            const int getsockopt_result = ::getsockopt(native, SOL_SOCKET, SO_ERROR,
                reinterpret_cast<char*>(&socket_error), &error_size);
#else
            socklen_t error_size = sizeof(socket_error);
            const int getsockopt_result = ::getsockopt(native, SOL_SOCKET, SO_ERROR, &socket_error, &error_size);
#endif
            if (getsockopt_result != 0) {
#ifdef _WIN32
                error = asio::error_code(WSAGetLastError(), asio::error::get_system_category());
#else
                error = asio::error_code(errno, asio::error::get_system_category());
#endif
                break;
            }
            if (socket_error == 0) {
                connected = true;
                error.clear();
            } else {
                error = asio::error_code(socket_error, asio::error::get_system_category());
            }
            break;
        }
        if (connected) break;
        socket->close();
        if (std::chrono::steady_clock::now() >= deadline) {
            return Result<TcpSocket>::failure(make_error(ErrorCode::Timeout, "Connection timed out."));
        }
    }
    if (cancelled && cancelled()) {
        socket->close();
        return Result<TcpSocket>::failure(make_error(ErrorCode::NetworkError, "Connection cancelled."));
    }
    if (!connected) {
        return Result<TcpSocket>::failure(make_error(ErrorCode::NetworkError, asio_error_message("connect", error)));
    }
    socket->non_blocking(false, error);
    if (error) {
        socket->close();
        return Result<TcpSocket>::failure(make_error(ErrorCode::NetworkError, asio_error_message("configure socket", error)));
    }

    // Disable Nagle so small audio packets are sent immediately instead of being coalesced.
    asio::error_code no_delay_error;
    socket->set_option(Tcp::no_delay(true), no_delay_error);

    return Result<TcpSocket>::success(TcpSocket(std::move(io), std::move(socket)));
}

Result<void> TcpSocket::send_all(std::span<const std::uint8_t> bytes)
{
    if (!valid()) {
        return Result<void>::failure(make_error(ErrorCode::NetworkError, "Cannot send on a closed socket."));
    }

    asio::error_code error;
    asio::write(*socket_, asio::buffer(bytes.data(), bytes.size()), error);
    if (error) {
        return Result<void>::failure(make_error(ErrorCode::NetworkError, asio_error_message("send", error)));
    }
    return Result<void>::success();
}

Result<void> TcpSocket::send_all_with_timeout(std::span<const std::uint8_t> bytes, std::uint32_t timeout_ms)
{
    std::scoped_lock operation_lock(socket_operation_mutex_);
    if (!valid() || timeout_ms == 0)
        return Result<void>::failure(make_error(ErrorCode::InvalidArgument, "Invalid TCP send timeout."));
    asio::error_code error;
    socket_->non_blocking(true, error);
    if (error) return Result<void>::failure(make_error(ErrorCode::NetworkError, asio_error_message("enable nonblocking send", error)));

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    std::size_t sent = 0;
    while (sent < bytes.size()) {
        const auto remaining = std::chrono::duration_cast<std::chrono::microseconds>(deadline - std::chrono::steady_clock::now());
        if (remaining <= std::chrono::microseconds::zero()) {
            error = asio::error::timed_out;
            break;
        }
        fd_set write_set;
        FD_ZERO(&write_set);
        const auto native = socket_->native_handle();
#ifdef _WIN32
        if (native == INVALID_SOCKET) { error = asio::error::bad_descriptor; break; }
#else
        if (native < 0 || native >= FD_SETSIZE) { error = asio::error::bad_descriptor; break; }
#endif
        FD_SET(native, &write_set);
        const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(remaining);
        const auto microseconds = remaining - seconds;
        timeval wait { static_cast<long>(seconds.count()), static_cast<long>(microseconds.count()) };
#ifdef _WIN32
        const int ready = ::select(0, nullptr, &write_set, nullptr, &wait);
        constexpr int select_error = SOCKET_ERROR;
#else
        const int ready = ::select(native + 1, nullptr, &write_set, nullptr, &wait);
        constexpr int select_error = -1;
#endif
        if (ready == 0) { error = asio::error::timed_out; break; }
        if (ready == select_error) {
#ifdef _WIN32
            error = asio::error_code(WSAGetLastError(), asio::error::get_system_category());
#else
            error = asio::error_code(errno, asio::error::get_system_category());
#endif
            break;
        }
        const auto count = socket_->write_some(asio::buffer(bytes.data() + sent, bytes.size() - sent), error);
        if (error == asio::error::would_block || error == asio::error::try_again) { error.clear(); continue; }
        if (error) break;
        if (count == 0) { error = asio::error::eof; break; }
        sent += count;
    }
    asio::error_code restore_error;
    if (socket_->is_open()) socket_->non_blocking(false, restore_error);
    if (error == asio::error::timed_out)
        return Result<void>::failure(make_error(ErrorCode::Timeout, "Bounded TCP send timed out after "
            + std::to_string(timeout_ms) + " ms."));
    if (error) return Result<void>::failure(make_error(ErrorCode::NetworkError, asio_error_message("bounded TCP send", error)));
    if (restore_error) return Result<void>::failure(make_error(ErrorCode::NetworkError, asio_error_message("restore TCP blocking mode", restore_error)));
    return Result<void>::success();
}

Result<void> TcpSocket::set_send_buffer_size(std::size_t bytes)
{
    if (!valid() || bytes == 0 || bytes > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return Result<void>::failure(make_error(ErrorCode::InvalidArgument, "Invalid TCP send buffer size."));
    asio::error_code error;
    socket_->set_option(asio::socket_base::send_buffer_size(static_cast<int>(bytes)), error);
    if (error) return Result<void>::failure(make_error(ErrorCode::NetworkError, asio_error_message("set TCP send buffer", error)));
    return Result<void>::success();
}

Result<std::vector<std::uint8_t>> TcpSocket::receive_exact(std::size_t byte_count)
{
    if (!valid()) {
        return Result<std::vector<std::uint8_t>>::failure(make_error(ErrorCode::NetworkError, "Cannot receive on a closed socket."));
    }

    std::vector<std::uint8_t> output(byte_count);
    asio::error_code error;
    asio::read(*socket_, asio::buffer(output.data(), output.size()), error);
    if (error) {
        return Result<std::vector<std::uint8_t>>::failure(make_error(ErrorCode::NetworkError, asio_error_message("receive", error)));
    }
    return Result<std::vector<std::uint8_t>>::success(std::move(output));
}

Result<std::vector<std::uint8_t>> TcpSocket::receive_with_timeout(std::size_t byte_count, std::uint32_t timeout_ms)
{
    if (!valid()) {
        return Result<std::vector<std::uint8_t>>::failure(make_error(ErrorCode::NetworkError, "Cannot receive on a closed socket."));
    }

    std::vector<std::uint8_t> output(byte_count);
    if (byte_count == 0) return Result<std::vector<std::uint8_t>>::success(std::move(output));

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    std::size_t received = 0;
    while (received < output.size()) {
        const auto remaining = std::chrono::duration_cast<std::chrono::microseconds>(deadline - std::chrono::steady_clock::now());
        if (remaining <= std::chrono::microseconds::zero()) {
            return Result<std::vector<std::uint8_t>>::failure(make_error(ErrorCode::Timeout, "Receive timed out."));
        }

        fd_set read_set;
        FD_ZERO(&read_set);
        const auto native = socket_->native_handle();
        FD_SET(native, &read_set);
        const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(remaining);
        const auto microseconds = remaining - seconds;
        timeval wait { static_cast<long>(seconds.count()), static_cast<long>(microseconds.count()) };
#ifdef _WIN32
        const int ready = ::select(0, &read_set, nullptr, nullptr, &wait);
        constexpr int select_error = SOCKET_ERROR;
#else
        const int ready = ::select(native + 1, &read_set, nullptr, nullptr, &wait);
        constexpr int select_error = -1;
#endif
        if (ready == 0) {
            return Result<std::vector<std::uint8_t>>::failure(make_error(ErrorCode::Timeout, "Receive timed out."));
        }
        if (ready == select_error) {
#ifdef _WIN32
            const auto error = asio::error_code(WSAGetLastError(), asio::error::get_system_category());
#else
            const auto error = asio::error_code(errno, asio::error::get_system_category());
#endif
            return Result<std::vector<std::uint8_t>>::failure(
                make_error(ErrorCode::NetworkError, asio_error_message("receive_with_timeout", error)));
        }

        asio::error_code error;
        const auto count = socket_->read_some(asio::buffer(output.data() + received, output.size() - received), error);
        if (error == asio::error::would_block || error == asio::error::try_again) continue;
        if (error) {
            return Result<std::vector<std::uint8_t>>::failure(
                make_error(ErrorCode::NetworkError, asio_error_message("receive_with_timeout", error)));
        }
        if (count == 0) {
            return Result<std::vector<std::uint8_t>>::failure(make_error(ErrorCode::NetworkError, "Peer closed the connection."));
        }
        received += count;
    }
    return Result<std::vector<std::uint8_t>>::success(std::move(output));
}

void TcpSocket::close()
{
    std::scoped_lock operation_lock(socket_operation_mutex_);
    if (!socket_) {
        return;
    }

    asio::error_code ignored;
    if (socket_->is_open()) {
        socket_->shutdown(Tcp::socket::shutdown_both, ignored);
        socket_->close(ignored);
    }
}

bool TcpSocket::valid() const
{
    return socket_ && socket_->is_open();
}

std::string TcpSocket::peer_address() const
{
    asio::error_code error;
    if (!valid()) return {};
    auto endpoint = socket_->remote_endpoint(error);
    return error ? std::string {} : endpoint.address().to_string();
}

Result<void> TcpTransmitterServer::start(std::uint16_t port, ClientHandler handler)
{
    if (running_) {
        return Result<void>::failure(make_error(ErrorCode::InvalidState, "TCP server is already running."));
    }

    io_ = std::make_shared<asio::io_context>();
    asio::error_code error;
    const TcpSocket::Tcp::endpoint endpoint(TcpSocket::Tcp::v4(), port);
    acceptor_ = std::make_unique<TcpSocket::Tcp::acceptor>(*io_);
    acceptor_->open(endpoint.protocol(), error);
    if (error) {
        return Result<void>::failure(make_error(ErrorCode::NetworkError, asio_error_message("open", error)));
    }

    acceptor_->set_option(TcpSocket::Tcp::acceptor::reuse_address(true), error);
    if (error) {
        return Result<void>::failure(make_error(ErrorCode::NetworkError, asio_error_message("set reuse_address", error)));
    }

    acceptor_->bind(endpoint, error);
    if (error) {
        return Result<void>::failure(make_error(ErrorCode::NetworkError, asio_error_message("bind", error)));
    }

    acceptor_->listen(asio::socket_base::max_listen_connections, error);
    if (error) {
        return Result<void>::failure(make_error(ErrorCode::NetworkError, asio_error_message("listen", error)));
    }

    running_ = true;
    accept_thread_ = std::thread([this, handler = std::move(handler)] {
        while (running_) {
            // Each accepted client gets its own io_context so concurrent handler
            // threads never restart/run a shared context (that is a data race).
            auto client_io = std::make_shared<asio::io_context>();
            auto client_socket = std::make_shared<TcpSocket::Tcp::socket>(*client_io);
            asio::error_code accept_error;
            acceptor_->accept(*client_socket, accept_error);

            if (accept_error) {
                if (running_) {
                    Logger::warning(asio_error_message("accept", accept_error));
                }
                continue;
            }

            // Disable Nagle so small audio packets are sent immediately.
            asio::error_code no_delay_error;
            client_socket->set_option(TcpSocket::Tcp::no_delay(true), no_delay_error);

            ++accepted_clients_;
            std::shared_ptr<TcpSocket> socket(new TcpSocket(std::move(client_io), std::move(client_socket)));
            std::scoped_lock lock(client_threads_mutex_);
            client_threads_.emplace_back([handler, socket] {
                handler(socket);
            });
        }
    });

    return Result<void>::success();
}

void TcpTransmitterServer::stop()
{
    running_ = false;

    if (acceptor_) {
        asio::error_code ignored;
        acceptor_->cancel(ignored);
        acceptor_->close(ignored);
    }
    if (io_) {
        io_->stop();
    }

    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }

    std::scoped_lock lock(client_threads_mutex_);
    for (auto& thread : client_threads_) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    client_threads_.clear();
    acceptor_.reset();
    io_.reset();
}

bool TcpTransmitterServer::running() const
{
    return running_;
}

std::size_t TcpTransmitterServer::accepted_clients() const
{
    return accepted_clients_;
}

Result<void> TcpReceiverClient::connect(const std::string& host, std::uint16_t port)
{
    std::scoped_lock lock(mutex_);
    if (socket_.valid()) {
        return Result<void>::failure(make_error(ErrorCode::InvalidState, "TCP client is already connected."));
    }

    auto connected = TcpSocket::connect_to(host, port);
    if (!connected.ok()) {
        return Result<void>::failure(connected.error());
    }
    socket_ = std::move(connected.value());
    return Result<void>::success();
}

void TcpReceiverClient::disconnect()
{
    std::scoped_lock lock(mutex_);
    socket_.close();
}

bool TcpReceiverClient::connected() const
{
    std::scoped_lock lock(mutex_);
    return socket_.valid();
}

Result<void> TcpReceiverClient::send_all(std::span<const std::uint8_t> bytes)
{
    std::scoped_lock lock(mutex_);
    return socket_.send_all(bytes);
}

Result<std::vector<std::uint8_t>> TcpReceiverClient::receive_exact(std::size_t byte_count)
{
    std::scoped_lock lock(mutex_);
    return socket_.receive_exact(byte_count);
}

} // namespace shareaudio
