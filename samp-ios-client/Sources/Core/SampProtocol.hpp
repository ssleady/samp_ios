#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace samp {

// SA-MP 0.3.7 / open.mp network constants
constexpr uint16_t kDefaultPort = 7777;
constexpr uint32_t kSampVersion = 4057; // 0x0FD9 (0.3.7)
constexpr uint8_t  kNetGameVersion = 4057 & 0xFF;

// RakNet Packet IDs used in SA-MP
enum PacketId : uint8_t {
    ID_INTERNAL_PING                 = 6,
    ID_PING                          = 7,
    ID_PING_OPEN_CONNECTIONS         = 8,
    ID_CONNECTED_PONG                = 9,
    ID_REQUEST_STATIC_DATA           = 10,
    ID_CONNECTION_REQUEST            = 11,
    ID_AUTH_KEY                      = 12,
    ID_CONNECTION_REQUEST_ACCEPTED   = 34,
    ID_CONNECTION_ATTEMPT_FAILED     = 35,
    ID_NEW_INCOMING_CONNECTION       = 30,
    ID_NO_FREE_INCOMING_CONNECTIONS  = 31,
    ID_DISCONNECTION_NOTIFICATION    = 32,
    ID_CONNECTION_LOST               = 33,
    ID_CONNECTION_BANNED             = 36,
    ID_INVALID_PASSWORD              = 37,
    ID_MODIFIED_PACKET               = 38,
    ID_RPC                           = 20,
    ID_OPEN_CONNECTION_REQUEST       = 24,
    ID_OPEN_CONNECTION_REPLY         = 26,
};

// SA-MP RPC IDs
enum RpcId : uint8_t {
    RPC_ClientJoin       = 25,
    RPC_ServerCommand    = 50,
    RPC_ShowDialog       = 61,
    RPC_DialogResponse   = 62,
    RPC_ClientMessage    = 93,
    RPC_Chat             = 101,
    RPC_InitGame         = 139,
};

enum class ConnectionState {
    Disconnected,
    Querying,
    Connecting,
    Connected,
    Error
};

struct ServerInfo {
    bool reachable = false;
    bool passworded = false;
    uint16_t players = 0;
    uint16_t maxPlayers = 0;
    int pingMs = -1;
    std::string hostname;
    std::string gamemode;
    std::string language;
};

struct DialogData {
    int16_t id = -1;
    uint8_t style = 0;
    std::string title;
    std::string button1;
    std::string button2;
    std::string info;
};

struct ChatLine {
    uint32_t rgba = 0xFFFFFFFF;
    std::string text;
};

} // namespace samp
