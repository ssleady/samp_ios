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

bool resolveHost(const std::string& host, uint16_t port, sockaddr_in& outAddr) {
    struct addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;

    struct addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) {
        return false;
    }

    auto* ipv4 = reinterpret_cast<sockaddr_in*>(res->ai_addr);
    outAddr = *ipv4;
    outAddr.sin_port = htons(port);
    freeaddrinfo(res);
    return true;
}

std::vector<uint8_t> buildQueryPacket(const sockaddr_in& addr, uint16_t port, char opcode) {
    std::vector<uint8_t> pkt(11, 0);
    pkt[0] = 'S';
    pkt[1] = 'A';
    pkt[2] = 'M';
    pkt[3] = 'P';

    uint32_t ip = addr.sin_addr.s_addr;
    std::memcpy(&pkt[4], &ip, 4);
    pkt[8] = static_cast<uint8_t>(port & 0xFF);
    pkt[9] = static_cast<uint8_t>((port >> 8) & 0xFF);
    pkt[10] = static_cast<uint8_t>(opcode);
    return pkt;
}

bool readLenString32(const uint8_t* data, size_t len, size_t& offset, std::string& out) {
    if (offset + 4 > len) return false;
    uint32_t strLen = 0;
    std::memcpy(&strLen, data + offset, 4);
    offset += 4;
    if (strLen > 4096 || offset + strLen > len) return false;
    out.assign(reinterpret_cast<const char*>(data + offset), strLen);
    offset += strLen;
    return true;
}

} // namespace

ServerInfo SampQuery::queryServer(const std::string& host, uint16_t port, int timeoutMs) {
    ServerInfo info;
    sockaddr_in addr{};
    if (!resolveHost(host, port, addr)) {
        return info;
    }

    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) return info;

    // 1. Send 'p' (ping) packet
    auto pingPkt = buildQueryPacket(addr, port, 'p');
    pingPkt.push_back(0x12);
    pingPkt.push_back(0x34);
    pingPkt.push_back(0x56);
    pingPkt.push_back(0x78);

    auto startTime = std::chrono::steady_clock::now();
    sendto(sock, pingPkt.data(), pingPkt.size(), 0,
           reinterpret_cast<sockaddr*>(&addr), sizeof(addr));

    pollfd pfd{};
    pfd.fd = sock;
    pfd.events = POLLIN;

    uint8_t recvBuf[2048];
    if (poll(&pfd, 1, timeoutMs) > 0) {
        ssize_t n = recvfrom(sock, recvBuf, sizeof(recvBuf), 0, nullptr, nullptr);
        if (n >= 15 && std::memcmp(recvBuf, "SAMP", 4) == 0 && recvBuf[10] == 'p') {
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - startTime);
            info.pingMs = static_cast<int>(elapsed.count());
            info.reachable = true;
        }
    }

    // 2. Send 'i' (info) packet
    auto infoPkt = buildQueryPacket(addr, port, 'i');
    sendto(sock, infoPkt.data(), infoPkt.size(), 0,
           reinterpret_cast<sockaddr*>(&addr), sizeof(addr));

    if (poll(&pfd, 1, timeoutMs) > 0) {
        ssize_t n = recvfrom(sock, recvBuf, sizeof(recvBuf), 0, nullptr, nullptr);
        if (n > 16 && std::memcmp(recvBuf, "SAMP", 4) == 0 && recvBuf[10] == 'i') {
            info.reachable = true;
            size_t offset = 11;
            info.passworded = recvBuf[offset++] != 0;
            std::memcpy(&info.players, recvBuf + offset, 2);
            offset += 2;
            std::memcpy(&info.maxPlayers, recvBuf + offset, 2);
            offset += 2;

            readLenString32(recvBuf, static_cast<size_t>(n), offset, info.hostname);
            readLenString32(recvBuf, static_cast<size_t>(n), offset, info.gamemode);
            readLenString32(recvBuf, static_cast<size_t>(n), offset, info.language);
        }
    }

    close(sock);
    return info;
}

} // namespace samp
