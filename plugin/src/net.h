#pragma once
// Local UDP JSON transport thread. Owns both sockets-independent queues:
// inbound raw requests (net -> main) and outbound responses (main -> net).
// No XPLM calls happen here.
#include <atomic>
#include <string>

#include "queue.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace xpmcp {

struct Addr {
    sockaddr_in sa {};
    bool operator==(const Addr& o) const {
        return sa.sin_addr.s_addr == o.sa.sin_addr.s_addr && sa.sin_port == o.sa.sin_port;
    }
};

struct InMsg {
    std::string data;
    Addr from;
};

struct OutMsg {
    std::string data;
    Addr to;
};

class NetThread {
public:
    BoundedQueue<InMsg> inbound;
    BoundedQueue<OutMsg> outbound;

    // Binds 0.0.0.0:port and starts the worker thread. On failure fills *err.
    bool start(unsigned short port, std::string* err);
    void stop();

private:
    void run();

#ifdef _WIN32
    using SocketHandle = SOCKET;
    static constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
    using SocketHandle = int;
    static constexpr SocketHandle kInvalidSocket = -1;
#endif

    SocketHandle sock_ = kInvalidSocket;
    std::thread th_;
    std::atomic<bool> running_{false};
};

} // namespace xpmcp
