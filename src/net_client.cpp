#include "net_client.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <utility>

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <winsock2.h>
    #include <ws2tcpip.h>
    using me_socket_t = SOCKET;
    static constexpr me_socket_t BAD_SOCKET = INVALID_SOCKET;
    static int socket_close(me_socket_t s) { return closesocket(s); }
    static int socket_shutdown(me_socket_t s) { return shutdown(s, SD_BOTH); }
#else
    #include <arpa/inet.h>
    #include <netdb.h>
    #include <sys/socket.h>
    #include <unistd.h>
    using me_socket_t = int;
    static constexpr me_socket_t BAD_SOCKET = -1;
    static int socket_close(me_socket_t s) { return close(s); }
    static int socket_shutdown(me_socket_t s) { return shutdown(s, SHUT_RDWR); }
#endif

#ifndef _WIN32
    #ifdef MSG_NOSIGNAL
        #define ME_SEND_FLAGS MSG_NOSIGNAL
    #else
        #define ME_SEND_FLAGS 0
    #endif
#else
    #define ME_SEND_FLAGS 0
#endif

namespace {
std::vector<std::string> split(const std::string& s, char delim) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string part;
    while (std::getline(ss, part, delim)) out.push_back(part);
    return out;
}
float toFloat(const std::string& s, float fallback = 0.0f) {
    char* end = nullptr;
    const float v = std::strtof(s.c_str(), &end);
    return end && *end == '\0' ? v : fallback;
}
int toInt(const std::string& s, int fallback = 0) {
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    return end && *end == '\0' ? static_cast<int>(v) : fallback;
}
}

NetClient::~NetClient() { Disconnect(); }

void NetClient::Connect(const std::string& host, int port, const std::string& code,
                        const std::string& playerName, bool createRoom, bool preferDriver) {
    Disconnect();
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_ = NetState{};
        state_.status = "Connecting...";
    }
    running_ = true;
    worker_ = std::thread(&NetClient::Worker, this, host, port, code, playerName, createRoom, preferDriver);
}

void NetClient::Disconnect() {
    running_ = false;
    const auto raw = socket_.exchange(-1);
    if (raw >= 0) {
        const auto s = static_cast<me_socket_t>(raw);
        socket_shutdown(s);
        socket_close(s);
    }
    connected_ = false;
    if (worker_.joinable()) worker_.join();
    std::lock_guard<std::mutex> lock(stateMutex_);
    state_.connected = false;
    if (state_.status != "Not connected") state_.status = "Disconnected";
}

bool NetClient::SendLine(const std::string& line) {
    std::lock_guard<std::mutex> lock(sendMutex_);
    const auto raw = socket_.load();
    if (raw < 0) return false;
    const auto s = static_cast<me_socket_t>(raw);
    std::string payload = line + "\n";
    size_t sent = 0;
    while (sent < payload.size()) {
        const int n = static_cast<int>(send(s, payload.data() + sent,
                         static_cast<int>(payload.size() - sent), ME_SEND_FLAGS));
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

void NetClient::SendInput(float steer, float throttle, bool pulse) {
    std::ostringstream out;
    out << "INPUT|" << steer << "|" << throttle << "|" << (pulse ? 1 : 0);
    SendLine(out.str());
}

void NetClient::StartMatch() { SendLine("START"); }

NetState NetClient::Snapshot() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    NetState copy = state_;
    copy.connected = connected_.load();
    return copy;
}

void NetClient::Worker(std::string host, int port, std::string code,
                       std::string name, bool createRoom, bool preferDriver) {
#ifdef _WIN32
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2,2), &wsa) != 0) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.status = "Winsock initialization failed";
        running_ = false;
        return;
    }
#endif
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* result = nullptr;
    const std::string portText = std::to_string(port);
    const int gai = getaddrinfo(host.c_str(), portText.c_str(), &hints, &result);
    if (gai != 0) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.status = "Cannot resolve server address";
        running_ = false;
#ifdef _WIN32
        WSACleanup();
#endif
        return;
    }

    me_socket_t connectedSocket = BAD_SOCKET;
    for (addrinfo* p = result; p && running_; p = p->ai_next) {
        me_socket_t candidate = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (candidate == BAD_SOCKET) continue;
        if (connect(candidate, p->ai_addr, static_cast<int>(p->ai_addrlen)) == 0) {
            connectedSocket = candidate;
            break;
        }
        socket_close(candidate);
    }
    freeaddrinfo(result);

    if (connectedSocket == BAD_SOCKET || !running_) {
        if (connectedSocket != BAD_SOCKET) socket_close(connectedSocket);
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.status = "Connection failed. Check host and server.";
        running_ = false;
#ifdef _WIN32
        WSACleanup();
#endif
        return;
    }

    socket_ = static_cast<long long>(connectedSocket);
    connected_ = true;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.connected = true;
        state_.status = "Connected. Joining room...";
    }

    std::string safeName = name;
    std::replace(safeName.begin(), safeName.end(), '|', '_');
    std::replace(safeName.begin(), safeName.end(), '\n', '_');
    std::ostringstream join;
    if (createRoom) join << "CREATE|" << safeName << "|" << (preferDriver ? "D" : "G");
    else join << "JOIN|" << code << "|" << safeName << "|" << (preferDriver ? "D" : "G");
    SendLine(join.str());

    char buffer[2048];
    std::string pending;
    while (running_) {
        const int n = static_cast<int>(recv(connectedSocket, buffer, sizeof(buffer), 0));
        if (n <= 0) break;
        pending.append(buffer, static_cast<size_t>(n));
        size_t pos = 0;
        while ((pos = pending.find('\n')) != std::string::npos) {
            std::string line = pending.substr(0, pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            pending.erase(0, pos + 1);
            HandleLine(line);
        }
    }

    running_ = false;
    connected_ = false;
    const auto raw = socket_.exchange(-1);
    if (raw >= 0) socket_close(static_cast<me_socket_t>(raw));
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.connected = false;
        if (state_.status.find("failed") == std::string::npos &&
            state_.status.find("Cannot") == std::string::npos) {
            state_.status = "Server connection closed";
        }
    }
#ifdef _WIN32
    WSACleanup();
#endif
}

void NetClient::HandleLine(const std::string& line) {
    const auto f = split(line, '|');
    if (f.empty()) return;
    std::lock_guard<std::mutex> lock(stateMutex_);

    if (f[0] == "WELCOME" && f.size() >= 3) {
        state_.roomCode = f[2];
        state_.isDriver = f.size() >= 4 && f[3] == "DRIVER";
        state_.status = "Room connected";
        state_.connected = true;
        return;
    }
    if (f[0] == "ERROR" && f.size() >= 2) {
        state_.status = f[1];
        return;
    }
    if (f[0] != "STATE" || f.size() < 14) return;

    state_.roomCode = f[1];
    state_.playerCount = toInt(f[2]);
    state_.started = toInt(f[3]) != 0;
    state_.phase = f[4];
    state_.carX = toFloat(f[5]);
    state_.speed = toFloat(f[6]);
    state_.carHp = toFloat(f[7]);
    state_.teamHp = toFloat(f[8]);
    state_.bossHp = toFloat(f[9]);
    state_.bossZ = toFloat(f[10], -100.0f);
    state_.elapsed = toFloat(f[11]);

    state_.enemies.clear();
    if (!f[12].empty()) {
        for (const auto& enemyText : split(f[12], ';')) {
            const auto v = split(enemyText, ',');
            if (v.size() >= 3) state_.enemies.push_back({toFloat(v[0]), toFloat(v[1]), toFloat(v[2])});
        }
    }
    state_.players.clear();
    if (!f[13].empty()) {
        for (const auto& p : split(f[13], ';')) state_.players.push_back(p);
    }
    state_.status = "Connected";
}
