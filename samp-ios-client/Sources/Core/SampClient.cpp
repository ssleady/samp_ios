#include "SampClient.hpp"
#include "SampQuery.hpp"

#include "RakNetworkFactory.h"
#include "RakClientInterface.h"
#include "PacketEnumerations.h"
#include "BitStream.h"
#include "StringCompressor.h"
#include "SAMPRPC.h"
#include "samp_auth.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>

// Required by RakNet SocketLayer.cpp & RakClient.cpp (RAKSAMP_CLIENT)
int iPort = 7777;
int ScrHook_OnSendPacket(RakNet::BitStream*) { return 1; }
int ScrHook_OnSendRPC(int, RakNet::BitStream*) { return 1; }
int ScrHook_OnReceiveRPC(int, const char*, unsigned int) { return 1; }

namespace samp {

namespace {

SampClient* g_activeClient = nullptr;
std::mutex g_clientMutex;

std::string resolveToIpv4(const std::string& host) {
    struct addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    struct addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) {
        return "";
    }
    char buf[INET_ADDRSTRLEN] = {0};
    auto* ipv4 = reinterpret_cast<sockaddr_in*>(res->ai_addr);
    inet_ntop(AF_INET, &ipv4->sin_addr, buf, sizeof(buf));
    freeaddrinfo(res);
    return std::string(buf);
}

void generateGpci(char* out, size_t maxLen) {
    const char* sample = "ED4399810349553425252103495534252521034955";
    std::strncpy(out, sample, maxLen - 1);
    out[maxLen - 1] = '\0';
}

} // namespace

struct SampClient::Impl {
    RakClientInterface* rakClient = nullptr;
    std::mutex rpcMutex;

    static void onRpcClientMessage(RPCParameters* rpcParams) {
        std::lock_guard<std::mutex> lock(g_clientMutex);
        if (!g_activeClient || !rpcParams || !rpcParams->input) return;

        RakNet::BitStream bs(rpcParams->input, (rpcParams->numberOfBitsOfData / 8) + 1, false);
        uint32_t color = 0xFFFFFFFF;
        uint32_t len = 0;
        if (!bs.Read(color) || !bs.Read(len)) return;
        if (len > 2048) len = 2048;

        std::string msg(len, '\0');
        if (len > 0) bs.Read(&msg[0], len);

        if (g_activeClient->onChat_) {
            g_activeClient->onChat_(ChatLine{color, msg});
        }
    }

    static void onRpcChat(RPCParameters* rpcParams) {
        std::lock_guard<std::mutex> lock(g_clientMutex);
        if (!g_activeClient || !rpcParams || !rpcParams->input) return;

        RakNet::BitStream bs(rpcParams->input, (rpcParams->numberOfBitsOfData / 8) + 1, false);
        uint16_t playerId = 0;
        uint8_t len = 0;
        if (!bs.Read(playerId) || !bs.Read(len)) return;

        std::string msg(len, '\0');
        if (len > 0) bs.Read(&msg[0], len);

        if (g_activeClient->onChat_) {
            g_activeClient->onChat_(ChatLine{0xFFE0E0E0, "[" + std::to_string(playerId) + "] " + msg});
        }
    }

    static void onRpcShowDialog(RPCParameters* rpcParams) {
        std::lock_guard<std::mutex> lock(g_clientMutex);
        if (!g_activeClient || !rpcParams || !rpcParams->input) return;

        RakNet::BitStream bs(rpcParams->input, (rpcParams->numberOfBitsOfData / 8) + 1, false);
        DialogData dlg;
        uint8_t titleLen = 0, btn1Len = 0, btn2Len = 0;
        if (!bs.Read(dlg.id) || !bs.Read(dlg.style)) return;

        if (!bs.Read(titleLen)) return;
        dlg.title.resize(titleLen);
        if (titleLen > 0) bs.Read(&dlg.title[0], titleLen);

        if (!bs.Read(btn1Len)) return;
        dlg.button1.resize(btn1Len);
        if (btn1Len > 0) bs.Read(&dlg.button1[0], btn1Len);

        if (!bs.Read(btn2Len)) return;
        dlg.button2.resize(btn2Len);
        if (btn2Len > 0) bs.Read(&dlg.button2[0], btn2Len);

        // Info string is compressed in SA-MP 0.3.7 (or plain in some forks); try ReadCompressed or remaining bytes
        char infoBuf[4096] = {0};
        if (StringCompressor::Instance()->DecodeString(infoBuf, sizeof(infoBuf), &bs)) {
            dlg.info = infoBuf;
        }

        if (g_activeClient->onDialog_) {
            g_activeClient->onDialog_(dlg);
        }
    }

    static void onRpcInitGame(RPCParameters* /*rpcParams*/) {
        std::lock_guard<std::mutex> lock(g_clientMutex);
        if (!g_activeClient) return;
        g_activeClient->emitLog("RPC_InitGame received! Joined server world.");
    }

    static void onRpcConnectionRejected(RPCParameters* rpcParams) {
        std::lock_guard<std::mutex> lock(g_clientMutex);
        if (!g_activeClient || !rpcParams || !rpcParams->input) return;
        RakNet::BitStream bs(rpcParams->input, (rpcParams->numberOfBitsOfData / 8) + 1, false);
        uint8_t reason = 0;
        bs.Read(reason);
        g_activeClient->emitLog("Connection rejected by server (reason=" + std::to_string(reason) + ")");
        g_activeClient->setState(ConnectionState::Error, "Rejected (" + std::to_string(reason) + ")");
        g_activeClient->running_.store(false);
    }
};

SampClient::SampClient() : impl_(std::make_unique<Impl>()) {}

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
    iPort = port;
    worker_ = std::thread(&SampClient::networkLoop, this, host, port, nickname, password);
}

void SampClient::disconnect() {
    running_.store(false);
    if (worker_.joinable()) {
        worker_.join();
    }
    if (impl_->rakClient) {
        impl_->rakClient->Disconnect(300);
        RakNetworkFactory::DestroyRakClientInterface(impl_->rakClient);
        impl_->rakClient = nullptr;
    }
    {
        std::lock_guard<std::mutex> lock(g_clientMutex);
        if (g_activeClient == this) g_activeClient = nullptr;
    }
    if (state_.load() != ConnectionState::Disconnected) {
        setState(ConnectionState::Disconnected, "Disconnected");
    }
}

void SampClient::sendChat(const std::string& text) {
    if (text.empty() || state_.load() != ConnectionState::Connected || !impl_->rakClient) return;
    std::lock_guard<std::mutex> lock(impl_->rpcMutex);

    RakNet::BitStream bs;
    if (text[0] == '/') {
        uint32_t len = static_cast<uint32_t>(text.size());
        bs.Write(len);
        bs.Write(text.data(), len);
        impl_->rakClient->RPC(&::RPC_ServerCommand, &bs, HIGH_PRIORITY, RELIABLE_ORDERED, 0, false, UNASSIGNED_NETWORK_ID, nullptr);
        emitLog("Command: " + text);
    } else {
        uint8_t len = static_cast<uint8_t>(std::min<size_t>(text.size(), 144));
        bs.Write(len);
        bs.Write(text.data(), len);
        impl_->rakClient->RPC(&::RPC_Chat, &bs, HIGH_PRIORITY, RELIABLE_ORDERED, 0, false, UNASSIGNED_NETWORK_ID, nullptr);
        if (onChat_) {
            onChat_(ChatLine{0xFFFFFFFF, nickname_ + ": " + text});
        }
    }
}

void SampClient::sendDialogResponse(int16_t dialogId, uint8_t button, int16_t listItem, const std::string& inputText) {
    if (state_.load() != ConnectionState::Connected || !impl_->rakClient) return;
    std::lock_guard<std::mutex> lock(impl_->rpcMutex);

    RakNet::BitStream bs;
    uint8_t inputLen = static_cast<uint8_t>(std::min<size_t>(inputText.size(), 128));
    bs.Write(dialogId);
    bs.Write(button);
    bs.Write(listItem);
    bs.Write(inputLen);
    if (inputLen > 0) {
        bs.Write(inputText.data(), inputLen);
    }
    impl_->rakClient->RPC(&::RPC_DialogResponse, &bs, HIGH_PRIORITY, RELIABLE_ORDERED, 0, false, UNASSIGNED_NETWORK_ID, nullptr);
}

void SampClient::networkLoop(std::string host, uint16_t port, std::string nickname, std::string password) {
    setState(ConnectionState::Connecting, "Resolving " + host);

    std::string ip = resolveToIpv4(host);
    if (ip.empty()) {
        emitLog("DNS resolve failed for " + host);
        setState(ConnectionState::Error, "DNS resolve failed");
        running_.store(false);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(g_clientMutex);
        g_activeClient = this;
    }

    impl_->rakClient = RakNetworkFactory::GetRakClientInterface();
    if (!impl_->rakClient) {
        setState(ConnectionState::Error, "RakClient init failed");
        running_.store(false);
        return;
    }

    impl_->rakClient->SetMTUSize(576);
    if (!password.empty()) {
        impl_->rakClient->SetPassword(password.c_str());
    }

    impl_->rakClient->RegisterAsRemoteProcedureCall(&::RPC_ClientMessage, Impl::onRpcClientMessage);
    impl_->rakClient->RegisterAsRemoteProcedureCall(&::RPC_Chat, Impl::onRpcChat);
    impl_->rakClient->RegisterAsRemoteProcedureCall(&::RPC_ScrDialogBox, Impl::onRpcShowDialog);
    impl_->rakClient->RegisterAsRemoteProcedureCall(&::RPC_InitGame, Impl::onRpcInitGame);
    impl_->rakClient->RegisterAsRemoteProcedureCall(&::RPC_ConnectionRejected, Impl::onRpcConnectionRejected);

    emitLog("RakNet connecting to " + ip + ":" + std::to_string(port) + "...");
    if (!impl_->rakClient->Connect(ip.c_str(), port, 0, 0, 5)) {
        emitLog("RakClient::Connect() returned false");
        setState(ConnectionState::Error, "Connect failed");
        running_.store(false);
        return;
    }

    while (running_.load()) {
        Packet* pkt = impl_->rakClient->Receive();
        while (pkt && running_.load()) {
            uint8_t pktId = pkt->data[0];

            switch (pktId) {
                case ID_AUTH_KEY: {
                    const char* challengeIn = reinterpret_cast<const char*>(pkt->data + 2);
                    const char* authKey = nullptr;
                    for (int x = 0; x < 512; ++x) {
                        if (std::strcmp(challengeIn, AuthKeyTable[x][0]) == 0) {
                            authKey = AuthKeyTable[x][1];
                            break;
                        }
                    }
                    if (authKey) {
                        RakNet::BitStream bsKey;
                        uint8_t authKeyLen = static_cast<uint8_t>(std::strlen(authKey));
                        bsKey.Write(static_cast<uint8_t>(ID_AUTH_KEY));
                        bsKey.Write(authKeyLen);
                        bsKey.Write(authKey, authKeyLen);
                        impl_->rakClient->Send(&bsKey, SYSTEM_PRIORITY, RELIABLE, 0);
                        emitLog("Sent ID_AUTH_KEY challenge response");
                    } else {
                        emitLog("Unknown ID_AUTH_KEY challenge from server");
                    }
                    break;
                }

                case ID_CONNECTION_REQUEST_ACCEPTED: {
                    emitLog("ID_CONNECTION_REQUEST_ACCEPTED! Sending RPC_ClientJoin...");
                    RakNet::BitStream bsSucc(pkt->data, pkt->length, false);
                    bsSucc.IgnoreBits(8);  // ID_CONNECTION_REQUEST_ACCEPTED
                    bsSucc.IgnoreBits(32); // binaryAddress
                    bsSucc.IgnoreBits(16); // port

                    uint16_t myPlayerId = 0;
                    uint32_t uiChallenge = 0;
                    bsSucc.Read(myPlayerId);
                    bsSucc.Read(uiChallenge);

                    int iVersion = 4057; // 0.3.7
                    uint32_t challengeResp = uiChallenge ^ static_cast<uint32_t>(iVersion);
                    uint8_t byteMod = 1;

                    char gpci[64] = {0};
                    generateGpci(gpci, sizeof(gpci));
                    uint8_t gpciLen = static_cast<uint8_t>(std::strlen(gpci));
                    uint8_t nameLen = static_cast<uint8_t>(std::min<size_t>(nickname.size(), 24));
                    const char* clientVer = "0.3.7";
                    uint8_t verLen = static_cast<uint8_t>(std::strlen(clientVer));

                    RakNet::BitStream bsSend;
                    bsSend.Write(iVersion);
                    bsSend.Write(byteMod);
                    bsSend.Write(nameLen);
                    bsSend.Write(nickname.data(), nameLen);
                    bsSend.Write(challengeResp);
                    bsSend.Write(gpciLen);
                    bsSend.Write(gpci, gpciLen);
                    bsSend.Write(verLen);
                    bsSend.Write(clientVer, verLen);

                    impl_->rakClient->RPC(&::RPC_ClientJoin, &bsSend, HIGH_PRIORITY, RELIABLE, 0, false, UNASSIGNED_NETWORK_ID, nullptr);
                    setState(ConnectionState::Connected, "Connected (ID " + std::to_string(myPlayerId) + ")");
                    break;
                }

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

                case ID_CONNECTION_ATTEMPT_FAILED:
                    emitLog("Connection attempt failed (no response)");
                    setState(ConnectionState::Error, "Attempt failed");
                    running_.store(false);
                    break;

                case ID_DISCONNECTION_NOTIFICATION:
                case ID_CONNECTION_LOST:
                    emitLog("Disconnected by server");
                    setState(ConnectionState::Disconnected, "Disconnected");
                    running_.store(false);
                    break;

                default:
                    break;
            }

            impl_->rakClient->DeallocatePacket(pkt);
            pkt = running_.load() ? impl_->rakClient->Receive() : nullptr;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
}

} // namespace samp
