// Minimal TCP/UDP sockets for the device link (Winsock on Windows, BSD
// sockets elsewhere). Only what the laptop-side server, the discovery beacon
// and the fake device need; no platform headers leak out of this file.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace toy::link {

using SocketHandle = intptr_t;
constexpr SocketHandle kNoSocket = -1;

// Starts Winsock once (no-op elsewhere). Safe to call many times.
bool netInit();
void closeSocket(SocketHandle s);
// Ends the connection both ways, so a thread blocked on it comes back; close it after.
void shutdownSocket(SocketHandle s);

// Listens on port (0 = any free port) on all interfaces, or 127.0.0.1 only.
// boundPort receives the real port.
SocketHandle tcpListen(uint16_t port, bool loopbackOnly, uint16_t& boundPort, std::string& error);
// Accepts one waiting connection (call after the listener is readable).
SocketHandle tcpAccept(SocketHandle listener, std::string& peerAddress);
// Connects with a timeout. host is a dotted IPv4 address or a name.
SocketHandle tcpConnect(const std::string& host, uint16_t port, int timeoutMs, std::string& error);
// Blocking send of the whole buffer (sockets are blocking for writes).
bool sendAll(SocketHandle s, const uint8_t* data, size_t len);
// >0 bytes read, 0 peer closed, -1 error. Call after the socket is readable.
long recvSome(SocketHandle s, uint8_t* out, size_t cap);

// Waits up to timeoutMs for any of the sockets to become readable. ready[i]
// is set for each readable one. Returns false on error or timeout.
bool waitReadable(const std::vector<SocketHandle>& sockets, int timeoutMs, std::vector<bool>& ready);

// UDP socket bound to port on all interfaces (0 = any), broadcast allowed.
SocketHandle udpOpen(uint16_t port, std::string& error);
bool udpSendTo(SocketHandle s, const std::string& host, uint16_t port, const std::string& data);
// Reads one datagram if one is waiting (call after readable).
bool udpRecvFrom(SocketHandle s, std::string& data, std::string& fromHost, uint16_t& fromPort);

// The address other machines on the LAN most likely reach this one at
// ("192.168.1.20"); "127.0.0.1" if there is no network.
std::string primaryIPv4();
// This machine's name, for the beacon and the window.
std::string hostName();

}  // namespace toy::link
