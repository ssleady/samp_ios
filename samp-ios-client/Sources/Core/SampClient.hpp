#pragma once

#include "SampProtocol.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>

namespace samp {

class SampClient {
public:
    using StateCallback = std::function<void(ConnectionState, const std::string& reason)>;
    using LogCallback = std::function<void(const std::string& line)>;
    using ChatCallback = std::function<void(const ChatLine& line)>;
    using DialogCallback = std::function<void(const DialogData& dialog)>;
    using ServerInfoCallback = std::function<void(const ServerInfo& info)>;

    SampClient();
    ~SampClient();

    SampClient(const SampClient&) = delete;
    SampClient& operator=(const SampClient&) = delete;

    void setStateCallback(StateCallback cb) { onState_ = std::move(cb); }
    void setLogCallback(LogCallback cb) { onLog_ = std::move(cb); }
    void setChatCallback(ChatCallback cb) { onChat_ = std::move(cb); }
    void setDialogCallback(DialogCallback cb) { onDialog_ = std::move(cb); }
    void setServerInfoCallback(ServerInfoCallback cb) { onServerInfo_ = std::move(cb); }

    void queryAsync(const std::string& host, uint16_t port);
    void connect(const std::string& host, uint16_t port, const std::string& nickname, const std::string& password = "");
    void disconnect();

    void sendChat(const std::string& text);
    void sendDialogResponse(int16_t dialogId, uint8_t button, int16_t listItem, const std::string& inputText);

    ConnectionState state() const { return state_.load(); }

private:
    void networkLoop(std::string host, uint16_t port, std::string nickname, std::string password);
    void setState(ConnectionState newState, const std::string& reason = "");
    void emitLog(const std::string& msg);

    struct Impl;
    std::unique_ptr<Impl> impl_;

    std::atomic<bool> running_{false};
    std::atomic<ConnectionState> state_{ConnectionState::Disconnected};
    std::thread worker_;
    std::string nickname_;

    StateCallback onState_;
    LogCallback onLog_;
    ChatCallback onChat_;
    DialogCallback onDialog_;
    ServerInfoCallback onServerInfo_;
};

} // namespace samp
