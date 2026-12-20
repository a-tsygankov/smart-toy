// Improv Wi-Fi over serial (https://www.improv-wifi.com/serial/), version 1.
//
// Lets a browser page (ESP Web Tools) or a laptop script send the home Wi-Fi
// name and password over the USB cable, so the toy never needs a keyboard or
// its own access point. Frame on the wire:
//
//   "IMPROV" | version 1 | type | length | data[length] | checksum
//
// checksum = low byte of the sum of every byte before it. A host sends RPC
// frames (type 3) whose data is: command | length | payload. The device sends
// its state (1), errors (2) and RPC results (4, data: command | length |
// strings, each prefixed by its length).
//
// The parser takes bytes one at a time so log text on the same port is skipped.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace toy::front::improv {

enum class State : uint8_t { Ready = 0x02, Provisioning = 0x03, Provisioned = 0x04 };
enum class Error : uint8_t { None = 0x00, InvalidRpc = 0x01, UnknownRpc = 0x02, UnableToConnect = 0x03, Unknown = 0xFF };
enum class Type : uint8_t { CurrentState = 0x01, ErrorState = 0x02, Rpc = 0x03, RpcResult = 0x04 };
enum class Command : uint8_t { None = 0x00, WifiSettings = 0x01, GetState = 0x02, GetInfo = 0x03, GetNetworks = 0x04 };

struct Request {
    Command command = Command::None;
    std::string ssid;      // WifiSettings
    std::string password;  // WifiSettings
};

// Byte-at-a-time parser.
class Parser {
public:
    enum class Result { Pending, Request, BadFrame };
    // Feed one byte. On Request, req holds the command; on BadFrame the host
    // should be told InvalidRpc (bad checksum or malformed RPC).
    Result feed(uint8_t byte, Request& req);

private:
    std::vector<uint8_t> buf_;
};

std::vector<uint8_t> frame(Type type, const std::vector<uint8_t>& data);
std::vector<uint8_t> stateFrame(State s);
std::vector<uint8_t> errorFrame(Error e);
std::vector<uint8_t> rpcResult(Command c, const std::vector<std::string>& strings);
// Builds an RPC request frame (what a host sends; used by tests and tools).
std::vector<uint8_t> rpcRequest(Command c, const std::vector<std::string>& strings);

}  // namespace toy::front::improv
