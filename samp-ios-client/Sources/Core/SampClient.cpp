#include "SampClient.hpp"
#include "SampQuery.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <vector>

namespace samp {

namespace {

// SA-MP port-based XOR obfuscation used for RakNet datagrams
void sampEncrypt(uint8_t* dst, const uint8_t* src, size_t len, uint16_t port, bool decrypt) {
    static const uint8_t kSampEncrTable[256] = {
        0x27,0x69,0xFD,0x87,0x60,0x7D,0x83,0x02,0xF2,0x3F,0x71,0x99,0xA3,0x7C,0x1B,0x9D,
        0x76,0x30,0x23,0x25,0xC5,0x82,0x9B,0xEB,0x1E,0xFA,0x46,0x4F,0x98,0xC9,0x37,0x88,
        0x18,0xA2,0x68,0xD6,0xD7,0x22,0xD1,0x74,0x7A,0x79,0x2E,0xD2,0x6D,0x48,0x0F,0xB1,
        0x62,0x97,0xBC,0x8B,0x59,0x7F,0x29,0xB6,0xB9,0x61,0xBE,0xC8,0xC1,0xC6,0x40,0xEF,
        0x11,0x6A,0xA5,0xC7,0x3A,0xF4,0x4C,0x13,0x6C,0x2B,0x1C,0x54,0x56,0x55,0x53,0xA8,
        0xDC,0x9C,0x9A,0x16,0xDD,0xB0,0xF5,0x2D,0xFF,0xDE,0x8A,0x90,0xFC,0x95,0xEC,0x31,
        0x85,0xC2,0x01,0x06,0xDB,0x28,0xD8,0xEA,0xA0,0xDA,0x10,0x0E,0xF0,0x2A,0x6B,0x21,
        0xF1,0x86,0xFB,0x65,0xE1,0x6F,0xF6,0x26,0x33,0x39,0xAE,0xBF,0xD4,0xE2,0xE9,0xB4,
        0x75,0x3E,0x4E,0x1A,0x42,0x35,0xB5,0x64,0x2C,0x84,0x4B,0x9E,0x05,0x6E,0x0A,0xC4,
        0x19,0xCE,0x78,0x0B,0x8E,0x38,0xCF,0xDF,0x8F,0x15,0xAD,0x4D,0x92,0x09,0x5E,0x24,
        0xF8,0x08,0x93,0xD9,0xF9,0xC3,0x4A,0xCB,0x0C,0x17,0xCD,0x57,0x14,0x94,0xAA,0x80,
        0x91,0xF7,0xBD,0x77,0xA7,0x20,0x47,0x81,0xD5,0x34,0xE4,0xE7,0xE5,0xBA,0x67,0xE8,
        0xEE,0x44,0x89,0xB2,0xCC,0x5C,0x07,0x12,0x36,0x72,0x8D,0xA4,0x43,0x5F,0xE0,0x3D,
        0x66,0xCA,0xAC,0x1F,0xB7,0x52,0x96,0x1D,0xE6,0x70,0x5B,0xD3,0xBB,0x51,0x03,0x58,
        0x0D,0x41,0x49,0x7E,0x9F,0x3B,0x2F,0x5A,0x63,0x5D,0xC0,0xA1,0xB8,0x8C,0xF3,0xD0,
        0x04,0x7B,0xFE,0xA9,0xED,0x32,0x3C,0x73,0xA6,0xE3,0x50,0x00,0xB3,0xAB,0x45,0xAF
    };

    uint8_t bPortLow = static_cast<uint8_t>(port & 0xFF);
    uint8_t bPortHigh = static_cast<uint8_t>((port >> 8) & 0xFF);

    if (!decrypt) {
        uint8_t checksum = 0;
        for (size_t i = 0; i < len; ++i) {
            checksum ^= src[i];
        }
        dst[0] = checksum;
        for (size_t i = 0; i < len; ++i) {
            uint8_t b = kSampEncrTable[src[i]];
            b ^= (i & 1) ? bPortHigh : bPortLow;
            dst[i + 1] = b;
        }
    } else {
        for (size_t i = 0; i < len; ++i) {
            uint8_t b = src[i] ^ ((i & 1) ? bPortHigh : bPortLow);
            for (int k = 0; k < 256; ++k) {
                if (kSampEncrTable[k] == b) {
                    dst[i] = static_cast<uint8_t>(k);
                    break;
                }
            }
        }
    }
}

uint32_t currentTimeMs() {
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

} // namespace

SampClient::SampClient() = default;

SampClient::~SampClient() {
    disconnect();
}

void SampClient::setState(ConnectionState newState, const std::string& reason) {
    state_.store(newState);
    if (onState_) onState_(newState, reason);
}

void SampClient::emitLog(const std::string& msg) {
    if (onLog_) onLog_(msg);
}

void SampClient::queryAsync(const std::string& host, uint16_t port) {
    std::thread([this, host, port]() {
        emitLog("Querying " + host + ":" + std::to_string(port) + "...");
        ServerInfo info = SampQuery::queryServer(host, port);
        if (info.reachable) {
            emitLog("Server online: " + info.hostname + " (" + std::to_string(info.players) + "/" +
                    std::to_string(info.maxPlayers) + ", ping " + std::to_string(info.pingMs) + " ms)");
        } else {
            emitLog("Server did not respond to SA-MP Query.");
        }
        if (onServerInfo_) onServerInfo_(info);
    }).detach();
}

void SampClient::connect(const std::string& host, uint16_t port, const std::string& nickname, const std::string& password) {
    disconnect();
    running_.store(true);
    nickname_ = nickname;
    password_ = password;
    serverPort_ = port;
    worker_ = std::thread(&SampClient::networkLoop, this, host, port, nickname, password);
}

void SampClient::disconnect() {
    running_.store(false);
    if (sock_ >= 0) {
        uint8_t disc = ID_DISCONNECTION_NOTIFICATION;
        sendRaw(&disc, 1);
        close(sock_);
        sock_ = -1;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    if (state_.load() != ConnectionState::Disconnected) {
        setState(ConnectionState::Disconnected, "Disconnected");
    }
}

bool SampClient::sendRaw(const uint8_t* data, size_t len) {
    std::lock_guard<std::mutex> lock(sendMutex_);
    if (sock_ < 0 || !data || len == 0) return false;

    std::vector<uint8_t> encrypted(len + 1);
    sampEncrypt(encrypted.data(), data, len, serverPort_, false);
    ssize_t sent = send(sock_, encrypted.data(), encrypted.size(), 0);
    return sent == static_cast<ssize_t>(encrypted.size());
}

void SampClient::sendOpenConnectionRequest() {
    uint8_t pkt[2] = { ID_OPEN_CONNECTION_REQUEST, kNetGameVersion };
    sendRaw(pkt, sizeof(pkt));
    emitLog("Sent ID_OPEN_CONNECTION_REQUEST");
}

void SampClient::sendConnectionRequest(const std::string& password) {
    BitStream bs;
    uint8_t id = ID_CONNECTION_REQUEST;
    bs.write(id);
    if (!password.empty()) {
        bs.writeBytes(password.data(), password.size());
    }
    sendRaw(bs.data(), bs.byteLength());
    emitLog("Sent ID_CONNECTION_REQUEST");
}

void SampClient::sendClientJoin(const std::string& nickname) {
    BitStream bs;
    uint32_t version = kSampVersion;
    uint8_t mod = 1;
    uint32_t challenge = 0;

    bs.write(version);
    bs.write(mod);
    bs.writeString8(nickname);
    bs.write(challenge);
    bs.writeString8("ED4399810349553425252103495534252521034955"); // client serial placeholder
    bs.writeString8("0.3.7");

    sendRpc(RPC_ClientJoin, bs);
    emitLog("Sent RPC_ClientJoin as " + nickname);
}

void SampClient::sendRpc(uint8_t rpcId, const BitStream& params) {
    BitStream bs;
    uint8_t pktId = ID_RPC;
    bs.write(pktId);
    bs.write(rpcId);
    uint32_t bitLen = static_cast<uint32_t>(params.bitLength());
    bs.write(bitLen);
    if (bitLen > 0) {
        bs.writeBits(params.data(), bitLen);
    }
    sendRaw(bs.data(), bs.byteLength());
}

void SampClient::sendChat(const std::string& text) {
    if (text.empty() || state_.load() != ConnectionState::Connected) return;
    BitStream bs;
    if (text[0] == '/') {
        bs.writeString32(text);
        sendRpc(RPC_ServerCommand, bs);
        emitLog("Command: " + text);
    } else {
        bs.writeString8(text);
        sendRpc(RPC_Chat, bs);
        if (onChat_) {
            onChat_(ChatLine{0xFFFFFFFF, nickname_ + ": " + text});
        }
    }
}

void SampClient::sendDialogResponse(int16_t dialogId, uint8_t button, int16_t listItem, const std::string& inputText) {
    if (state_.load() != ConnectionState::Connected) return;
    BitStream bs;
    bs.write(dialogId);
    bs.write(button);
    bs.write(listItem);
    bs.writeString8(inputText);
    sendRpc(RPC_DialogResponse, bs);
}

void SampClient::networkLoop(std::string host, uint16_t port, std::string nickname, std::string password) {
    setState(ConnectionState::Connecting, "Resolving " + host);

    struct addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    struct addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) {
        emitLog("DNS resolve failed for " + host);
        setState(ConnectionState::Error, "DNS resolve failed");
        return;
    }

    sockaddr_in addr = *reinterpret_cast<sockaddr_in*>(res->ai_addr);
    addr.sin_port = htons(port);
    freeaddrinfo(res);

    sock_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock_ < 0) {
        setState(ConnectionState::Error, "Failed to create UDP socket");
        return;
    }

    if (::connect(sock_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        close(sock_);
        sock_ = -1;
        setState(ConnectionState::Error, "UDP connect failed");
        return;
    }

    sendOpenConnectionRequest();

    pollfd pfd{};
    pfd.fd = sock_;
    pfd.events = POLLIN;
    uint8_t recvBuf[4096];

    while (running_.load()) {
        int pr = poll(&pfd, 1, 100);
        if (pr > 0 && (pfd.revents & POLLIN)) {
            ssize_t n = recv(sock_, recvBuf, sizeof(recvBuf), 0);
            if (n > 1) {
                std::vector<uint8_t> decrypted(static_cast<size_t>(n));
                sampEncrypt(decrypted.data(), recvBuf, static_cast<size_t>(n), serverPort_, true);
                handleIncomingPacket(decrypted.data(), decrypted.size());
            }
        }
    }
}

void SampClient::handleIncomingPacket(const uint8_t* data, size_t len) {
    if (!data || len == 0) return;
    uint8_t pktId = data[0];

    switch (pktId) {
        case ID_OPEN_CONNECTION_REPLY:
            emitLog("Received ID_OPEN_CONNECTION_REPLY");
            sendConnectionRequest(password_);
            break;

        case ID_CONNECTION_REQUEST_ACCEPTED:
            emitLog("Received ID_CONNECTION_REQUEST_ACCEPTED");
            setState(ConnectionState::Connected, "Connected");
            sendClientJoin(nickname_);
            break;

        case ID_INVALID_PASSWORD:
            emitLog("Server rejected password");
            setState(ConnectionState::Error, "Invalid password");
            running_.store(false);
            break;

        case ID_CONNECTION_BANNED:
            emitLog("You are banned from this server");
            setState(ConnectionState::Error, "Banned");
            running_.store(false);
            break;

        case ID_NO_FREE_INCOMING_CONNECTIONS:
            emitLog("Server is full");
            setState(ConnectionState::Error, "Server full");
            running_.store(false);
            break;

        case ID_DISCONNECTION_NOTIFICATION:
        case ID_CONNECTION_LOST:
            emitLog("Disconnected by server");
            setState(ConnectionState::Disconnected, "Server closed connection");
            running_.store(false);
            break;

        case ID_INTERNAL_PING: {
            BitStream out;
            uint8_t pongId = ID_CONNECTED_PONG;
            out.write(pongId);
            uint32_t t = currentTimeMs();
            out.write(t);
            out.write(t);
            sendRaw(out.data(), out.byteLength());
            break;
        }

        case ID_RPC: {
            if (len < 6) break;
            BitStream bs(data + 1, len - 1);
            uint8_t rpcId = 0;
            uint32_t bitLen = 0;
            if (!bs.read(rpcId) || !bs.read(bitLen)) break;
            handleRpc(rpcId, bs);
            break;
        }

        default:
            break;
    }
}

void SampClient::handleRpc(uint8_t rpcId, BitStream& bs) {
    switch (rpcId) {
        case RPC_ClientMessage: {
            uint32_t color = 0xFFFFFFFF;
            std::string msg;
            if (bs.read(color) && bs.readString32(msg)) {
                if (onChat_) onChat_(ChatLine{color, msg});
            }
            break;
        }

        case RPC_Chat: {
            uint16_t playerId = 0;
            std::string msg;
            if (bs.read(playerId) && bs.readString8(msg)) {
                if (onChat_) {
                    onChat_(ChatLine{0xFFE0E0E0, "[" + std::to_string(playerId) + "] " + msg});
                }
            }
            break;
        }

        case RPC_ShowDialog: {
            DialogData dlg;
            if (bs.read(dlg.id) && bs.read(dlg.style) &&
                bs.readString8(dlg.title) && bs.readString8(dlg.button1) &&
                bs.readString8(dlg.button2) && bs.readString8(dlg.info)) {
                if (onDialog_) onDialog_(dlg);
            }
            break;
        }

        default:
            break;
    }
}

} // namespace samp
