#include "toy/link/net.hpp"

#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using NativeSocket = SOCKET;
using SockLen = int;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <csignal>
using NativeSocket = int;
using SockLen = socklen_t;
#endif

namespace toy::link {

namespace {

NativeSocket native(SocketHandle s) { return static_cast<NativeSocket>(s); }
SocketHandle handle(NativeSocket s) {
#ifdef _WIN32
    return s == INVALID_SOCKET ? kNoSocket : static_cast<SocketHandle>(s);
#else
    return s < 0 ? kNoSocket : static_cast<SocketHandle>(s);
#endif
}

void setNonBlocking(SocketHandle s, bool on) {
#ifdef _WIN32
    u_long v = on ? 1 : 0;
    ioctlsocket(native(s), FIONBIO, &v);
#else
    int flags = fcntl(native(s), F_GETFL, 0);
    fcntl(native(s), F_SETFL, on ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK));
#endif
}

void setNoDelay(SocketHandle s) {
    int one = 1;
    setsockopt(native(s), IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof one);
}

std::string lastError() {
#ifdef _WIN32
    return "socket error " + std::to_string(WSAGetLastError());
#else
    return std::strerror(errno);
#endif
}

bool resolve(const std::string& host, uint16_t port, sockaddr_in& out) {
    std::memset(&out, 0, sizeof out);
    out.sin_family = AF_INET;
    out.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &out.sin_addr) == 1) return true;
    addrinfo hints{};
    hints.ai_family = AF_INET;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) return false;
    out.sin_addr = reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr;
    freeaddrinfo(res);
    return true;
}

std::string toString(const sockaddr_in& a) {
    char buf[INET_ADDRSTRLEN] = {};
    inet_ntop(AF_INET, &a.sin_addr, buf, sizeof buf);
    return buf;
}

}  // namespace

bool netInit() {
#ifdef _WIN32
    static const bool ok = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }();
    return ok;
#else
    // A device that vanishes mid-write must not kill the simulator.
    static const bool ok = [] {
        std::signal(SIGPIPE, SIG_IGN);
        return true;
    }();
    return ok;
#endif
}

void closeSocket(SocketHandle s) {
    if (s == kNoSocket) return;
#ifdef _WIN32
    closesocket(native(s));
#else
    ::close(native(s));
#endif
}

void shutdownSocket(SocketHandle s) {
    if (s == kNoSocket) return;
#ifdef _WIN32
    ::shutdown(native(s), SD_BOTH);
#else
    ::shutdown(native(s), SHUT_RDWR);
#endif
}

SocketHandle tcpListen(uint16_t port, bool loopbackOnly, uint16_t& boundPort, std::string& error) {
    netInit();
    SocketHandle s = handle(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (s == kNoSocket) {
        error = lastError();
        return kNoSocket;
    }
    int one = 1;
#ifndef _WIN32
    // Lets toy-sim restart at once on the same port (TIME_WAIT). On Windows
    // SO_REUSEADDR would let two programs share the port, so it is left off.
    setsockopt(native(s), SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof one);
#else
    (void)one;
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(loopbackOnly ? INADDR_LOOPBACK : INADDR_ANY);
    if (::bind(native(s), reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(native(s), 4) != 0) {
        error = "cannot listen on TCP port " + std::to_string(port) + ": " + lastError();
        closeSocket(s);
        return kNoSocket;
    }
    SockLen len = sizeof a;
    getsockname(native(s), reinterpret_cast<sockaddr*>(&a), &len);
    boundPort = ntohs(a.sin_port);
    return s;
}

SocketHandle tcpAccept(SocketHandle listener, std::string& peerAddress) {
    sockaddr_in a{};
    SockLen len = sizeof a;
    SocketHandle s = handle(::accept(native(listener), reinterpret_cast<sockaddr*>(&a), &len));
    if (s == kNoSocket) return kNoSocket;
    setNonBlocking(s, false);
    setNoDelay(s);
    peerAddress = toString(a);
    return s;
}

SocketHandle tcpConnect(const std::string& host, uint16_t port, int timeoutMs, std::string& error) {
    netInit();
    sockaddr_in a{};
    if (!resolve(host, port, a)) {
        error = "cannot resolve " + host;
        return kNoSocket;
    }
    SocketHandle s = handle(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (s == kNoSocket) {
        error = lastError();
        return kNoSocket;
    }
    setNonBlocking(s, true);
    int rc = ::connect(native(s), reinterpret_cast<sockaddr*>(&a), sizeof a);
    if (rc != 0) {
        fd_set w;
        FD_ZERO(&w);
        FD_SET(native(s), &w);
        fd_set e = w;
        timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        rc = ::select(static_cast<int>(native(s)) + 1, nullptr, &w, &e, &tv);
        int err = 0;
        SockLen len = sizeof err;
        getsockopt(native(s), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &len);
        if (rc <= 0 || err != 0 || !FD_ISSET(native(s), &w)) {
            error = "cannot connect to " + host + ":" + std::to_string(port) +
                    (rc == 0 ? " (timed out)" : " (refused or unreachable)");
            closeSocket(s);
            return kNoSocket;
        }
    }
    setNonBlocking(s, false);
    setNoDelay(s);
    return s;
}

bool sendAll(SocketHandle s, const uint8_t* data, size_t len) {
    while (len > 0) {
#ifdef _WIN32
        const int n = ::send(native(s), reinterpret_cast<const char*>(data), static_cast<int>(len), 0);
#else
        const ssize_t n = ::send(native(s), data, len, MSG_NOSIGNAL);
#endif
        if (n <= 0) return false;
        data += n;
        len -= static_cast<size_t>(n);
    }
    return true;
}

long recvSome(SocketHandle s, uint8_t* out, size_t cap) {
#ifdef _WIN32
    const int n = ::recv(native(s), reinterpret_cast<char*>(out), static_cast<int>(cap), 0);
#else
    const ssize_t n = ::recv(native(s), out, cap, 0);
#endif
    return n < 0 ? -1 : static_cast<long>(n);
}

bool waitReadable(const std::vector<SocketHandle>& sockets, int timeoutMs, std::vector<bool>& ready) {
    ready.assign(sockets.size(), false);
    fd_set r;
    FD_ZERO(&r);
    NativeSocket maxFd = 0;
    bool any = false;
    for (SocketHandle s : sockets) {
        if (s == kNoSocket) continue;
        FD_SET(native(s), &r);
        if (native(s) > maxFd) maxFd = native(s);
        any = true;
    }
    timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
    if (!any) {
#ifdef _WIN32
        Sleep(static_cast<DWORD>(timeoutMs));  // select() refuses empty sets on Windows
#else
        ::select(0, nullptr, nullptr, nullptr, &tv);
#endif
        return false;
    }
    const int rc = ::select(static_cast<int>(maxFd) + 1, &r, nullptr, nullptr, &tv);
    if (rc <= 0) return false;
    for (size_t i = 0; i < sockets.size(); ++i)
        if (sockets[i] != kNoSocket && FD_ISSET(native(sockets[i]), &r)) ready[i] = true;
    return true;
}

SocketHandle udpOpen(uint16_t port, std::string& error) {
    netInit();
    SocketHandle s = handle(::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
    if (s == kNoSocket) {
        error = lastError();
        return kNoSocket;
    }
    int one = 1;
    setsockopt(native(s), SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&one), sizeof one);
    setsockopt(native(s), SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof one);
#if defined(SO_REUSEPORT) && !defined(_WIN32)
    // macOS and the BSDs share a UDP port between programs only with this
    // (two simulators on one computer both hear probes).
    setsockopt(native(s), SOL_SOCKET, SO_REUSEPORT, reinterpret_cast<const char*>(&one), sizeof one);
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(native(s), reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
        error = "cannot open UDP port " + std::to_string(port) + ": " + lastError();
        closeSocket(s);
        return kNoSocket;
    }
    return s;
}

bool udpSendTo(SocketHandle s, const std::string& host, uint16_t port, const std::string& data) {
    sockaddr_in a{};
    if (!resolve(host, port, a)) return false;
    const long long n = ::sendto(native(s), data.data(), static_cast<int>(data.size()), 0, reinterpret_cast<sockaddr*>(&a),
                            sizeof a);
    return n == static_cast<long long>(data.size());
}

bool udpRecvFrom(SocketHandle s, std::string& data, std::string& fromHost, uint16_t& fromPort) {
    char buf[1500];
    sockaddr_in a{};
    SockLen len = sizeof a;
    const auto n = ::recvfrom(native(s), buf, sizeof buf, 0, reinterpret_cast<sockaddr*>(&a), &len);
    if (n < 0) return false;
    data.assign(buf, static_cast<size_t>(n));
    fromHost = toString(a);
    fromPort = ntohs(a.sin_port);
    return true;
}

std::string primaryIPv4() {
    netInit();
    // Connecting a UDP socket sends nothing; it only picks the outgoing interface.
    SocketHandle s = handle(::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
    if (s == kNoSocket) return "127.0.0.1";
    sockaddr_in a{};
    resolve("192.0.2.1", 9, a);  // TEST-NET-1: never routed, never contacted
    std::string ip = "127.0.0.1";
    if (::connect(native(s), reinterpret_cast<sockaddr*>(&a), sizeof a) == 0) {
        sockaddr_in me{};
        SockLen len = sizeof me;
        if (getsockname(native(s), reinterpret_cast<sockaddr*>(&me), &len) == 0 && me.sin_addr.s_addr != 0)
            ip = toString(me);
    }
    closeSocket(s);
    return ip;
}

std::string hostName() {
    netInit();
    char buf[256] = {};
    if (gethostname(buf, sizeof buf - 1) != 0) return "laptop";
    return buf;
}

}  // namespace toy::link
