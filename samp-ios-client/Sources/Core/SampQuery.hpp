#pragma once

#include "SampProtocol.hpp"
#include <string>

namespace samp {

class SampQuery {
public:
    /// Queries a SA-MP / open.mp server for info ('i') and ping ('p').
    static ServerInfo queryServer(const std::string& host, uint16_t port, int timeoutMs = 2000);
};

} // namespace samp
