#include "net.h"

#ifdef _WIN32
#pragma comment(lib, "ws2_32.lib")
#endif

namespace xpmcp {

bool NetThread::start(unsigned short port, std::string* err) {
    if (running_.load()) return true;

#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        if (err) *err = "WSAStartup failed";
        return false;
    }
#endif

    sock_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock_ == kInvalidSocket) {
        if (err) *err = "socket() failed";
#ifdef _WIN32
        WSACleanup();
#endif
        return false;
    }

    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (::bind(sock_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        if (err) *err = "bind() failed (port in use?)";
#ifdef _WIN32
        ::closesocket(sock_);
        WSACleanup();
#else
        ::close(sock_);
#endif
        sock_ = kInvalidSocket;
        return false;
    }

    // 100 ms recv timeout so the worker can observe stop() promptly.
#ifdef _WIN32
    DWORD tv = 100;
#else
    timeval tv {};
    tv.tv_sec = 0;
    tv.tv_usec = 100 * 1000;
#endif
    ::setsockopt(sock_, SOL_SOCKET, SO_RCVTIMEO,
                 reinterpret_cast<const char*>(&tv), sizeof(tv));

    running_.store(true);
    th_ = std::thread([this] { run(); });
    return true;
}

void NetThread::run() {
    InMsg in;
    while (running_.load()) {
        char buf[65536];
        sockaddr_in from {};
#ifdef _WIN32
        int fromLen = sizeof(from);
#else
        socklen_t fromLen = sizeof(from);
#endif
        const int n = ::recvfrom(sock_, buf, sizeof(buf), 0,
                                 reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (n > 0) {
            in.data.assign(buf, static_cast<size_t>(n));
            in.from.sa = from;
            inbound.push(std::move(in));
            in.data.clear();
        }
        // Non-blocking drain: blocking here would stall recvfrom while the
        // main thread waits on inbound.
        std::vector<OutMsg> outs;
        outbound.drain(outs);
        for (const OutMsg& out : outs) {
            ::sendto(sock_, out.data.data(), static_cast<int>(out.data.size()), 0,
                     reinterpret_cast<const sockaddr*>(&out.to.sa), sizeof(out.to.sa));
        }
    }
}

void NetThread::stop() {
    if (!running_.exchange(false)) return;
    inbound.close();
    outbound.close();
    if (th_.joinable()) th_.join();
    if (sock_ != kInvalidSocket) {
#ifdef _WIN32
        ::closesocket(sock_);
        WSACleanup();
#else
        ::close(sock_);
#endif
        sock_ = kInvalidSocket;
    }
}

} // namespace xpmcp
