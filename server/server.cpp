#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <winsock2.h>
    #include <ws2tcpip.h>
    using Socket = SOCKET;
    static constexpr Socket BAD_SOCKET = INVALID_SOCKET;
    static int closeSocket(Socket s) { return closesocket(s); }
    static int shutdownSocket(Socket s) { return shutdown(s, SD_BOTH); }
#else
    #include <arpa/inet.h>
    #include <netinet/in.h>
    #include <sys/socket.h>
    #include <unistd.h>
    using Socket = int;
    static constexpr Socket BAD_SOCKET = -1;
    static int closeSocket(Socket s) { return close(s); }
    static int shutdownSocket(Socket s) { return shutdown(s, SHUT_RDWR); }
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
struct Monster {
    float x = 0.0f;
    float z = -35.0f;
    float hp = 3.0f;
};

struct Player {
    int id = 0;
    std::string name;
    bool driver = false;
    float steer = 0.0f;
    float throttle = 0.0f;
    bool pulse = false;
    float pulseCooldown = 0.0f;
};

struct Room {
    std::string code;
    std::map<int, Player> players;
    std::vector<Monster> monsters;
    bool started = false;
    float elapsed = 0.0f;
    float carX = 0.0f;
    float speed = 0.0f;
    float carHp = 100.0f;
    float teamHp = 100.0f;
    float bossHp = 100.0f;
    float bossZ = -100.0f;
    float spawnTimer = 0.0f;
};

struct Client {
    Socket socket = BAD_SOCKET;
    std::atomic<bool> alive{true};
    std::mutex sendMutex;
    int playerId = 0;
    std::string roomCode;
};

std::mutex worldMutex;
std::mutex clientsMutex;
std::unordered_map<std::string, Room> rooms;
std::vector<std::shared_ptr<Client>> clients;
std::atomic<int> nextPlayerId{1};
std::mt19937 rng{std::random_device{}()};

std::vector<std::string> split(const std::string& s, char delim) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string part;
    while (std::getline(ss, part, delim)) out.push_back(part);
    return out;
}
float number(const std::string& s, float fallback = 0.0f) {
    char* end = nullptr;
    float v = std::strtof(s.c_str(), &end);
    return end && *end == '\0' ? v : fallback;
}
std::string cleanName(std::string s) {
    if (s.empty()) s = "Survivor";
    for (char& c : s) {
        if (c == '|' || c == ';' || c == ',' || c == '\n' || c == '\r') c = '_';
    }
    if (s.size() > 18) s.resize(18);
    return s;
}
bool sendLine(const std::shared_ptr<Client>& client, const std::string& line) {
    if (!client || !client->alive) return false;
    std::lock_guard<std::mutex> lock(client->sendMutex);
    std::string text = line + "\n";
    size_t sent = 0;
    while (sent < text.size()) {
        const int n = static_cast<int>(send(client->socket, text.data() + sent,
                                static_cast<int>(text.size() - sent), ME_SEND_FLAGS));
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}
std::string createCodeLocked() {
    std::uniform_int_distribution<int> dist(10000, 99999);
    for (;;) {
        const std::string code = std::to_string(dist(rng));
        if (rooms.find(code) == rooms.end()) return code;
    }
}
int playerCount(const Room& room) { return static_cast<int>(room.players.size()); }

std::string makeState(const Room& room) {
    std::ostringstream out;
    out << "STATE|" << room.code << "|" << room.players.size() << "|"
        << (room.started ? 1 : 0) << "|";
    const std::string phase = !room.started ? "LOBBY" :
        (room.elapsed < 25.0f ? "SHAFT" : (room.elapsed < 150.0f ? "ROAD" : "FINISH"));
    out << phase << "|" << std::fixed << std::setprecision(2)
        << room.carX << "|" << room.speed << "|" << room.carHp << "|"
        << room.teamHp << "|" << room.bossHp << "|" << room.bossZ << "|"
        << room.elapsed << "|";

    for (size_t i = 0; i < room.monsters.size(); ++i) {
        if (i) out << ";";
        out << room.monsters[i].x << "," << room.monsters[i].z << "," << room.monsters[i].hp;
    }
    out << "|";
    bool first = true;
    for (const auto& item : room.players) {
        if (!first) out << ";";
        first = false;
        out << item.second.name << "," << (item.second.driver ? "DRIVER" : "PULSE");
    }
    return out.str();
}

void joinRoom(const std::shared_ptr<Client>& client, const std::vector<std::string>& f, bool create) {
    if ((!create && f.size() < 4) || (create && f.size() < 3)) {
        sendLine(client, "ERROR|Invalid room request");
        return;
    }
    const std::string name = cleanName(create ? f[1] : f[2]);
    const bool wantsDriver = (create ? f[2] : f[3]) == "D";
    std::string code;
    int id = nextPlayerId++;

    {
        std::lock_guard<std::mutex> lock(worldMutex);
        if (create) {
            code = createCodeLocked();
            Room room;
            room.code = code;
            room.players.emplace(id, Player{id, name, true, 0.0f, 0.0f, false});
            room.monsters = {{-2.0f,-28.0f,3.0f},{2.5f,-42.0f,3.0f},{0.0f,-56.0f,3.0f}};
            rooms.emplace(code, std::move(room));
        } else {
            code = f[1];
            auto it = rooms.find(code);
            if (it == rooms.end()) {
                sendLine(client, "ERROR|Room not found");
                return;
            }
            if (it->second.started) {
                sendLine(client, "ERROR|Match already started");
                return;
            }
            if (playerCount(it->second) >= 5) {
                sendLine(client, "ERROR|Room is full (5/5)");
                return;
            }
            bool hasDriver = false;
            for (const auto& p : it->second.players) if (p.second.driver) hasDriver = true;
            const bool becomesDriver = wantsDriver && !hasDriver;
            it->second.players.emplace(id, Player{id, name, becomesDriver, 0.0f, 0.0f, false});
        }
        client->playerId = id;
        client->roomCode = code;
    }
    bool actualDriver = false;
    {
        std::lock_guard<std::mutex> lock(worldMutex);
        auto it = rooms.find(code);
        if (it != rooms.end()) {
            auto p = it->second.players.find(id);
            if (p != it->second.players.end()) actualDriver = p->second.driver;
        }
    }
    sendLine(client, "WELCOME|" + std::to_string(id) + "|" + code + "|" + (actualDriver ? "DRIVER" : "PULSE"));
}

void processCommand(const std::shared_ptr<Client>& client, const std::string& line) {
    const auto f = split(line, '|');
    if (f.empty()) return;
    if (f[0] == "CREATE") {
        joinRoom(client, f, true);
        return;
    }
    if (f[0] == "JOIN") {
        joinRoom(client, f, false);
        return;
    }

    std::lock_guard<std::mutex> lock(worldMutex);
    auto roomIt = rooms.find(client->roomCode);
    if (roomIt == rooms.end()) return;
    Room& room = roomIt->second;
    auto pIt = room.players.find(client->playerId);
    if (pIt == room.players.end()) return;
    Player& player = pIt->second;

    if (f[0] == "START") {
        if (playerCount(room) < 2) {
            sendLine(client, "ERROR|Need at least 2 players to start");
        } else {
            room.started = true;
            room.elapsed = 0.0f;
            sendLine(client, "ERROR|Match started");
        }
    } else if (f[0] == "INPUT" && f.size() >= 4) {
        const float steer = std::max(-1.0f, std::min(1.0f, number(f[1])));
        const float throttle = std::max(-1.0f, std::min(1.0f, number(f[2])));
        const bool pulse = number(f[3]) > 0.5f;
        if (player.driver) {
            player.steer = steer;
            player.throttle = throttle;
        }
        player.pulse = player.pulse || pulse;
    }
}

void removeClient(const std::shared_ptr<Client>& client) {
    {
        std::lock_guard<std::mutex> lock(worldMutex);
        auto it = rooms.find(client->roomCode);
        if (it != rooms.end()) {
            Room& room = it->second;
            auto p = room.players.find(client->playerId);
            const bool wasDriver = p != room.players.end() && p->second.driver;
            if (p != room.players.end()) room.players.erase(p);
            if (room.players.empty()) {
                rooms.erase(it);
            } else if (wasDriver) {
                room.players.begin()->second.driver = true;
            }
        }
    }
    client->alive = false;
    shutdownSocket(client->socket);
    closeSocket(client->socket);
    {
        std::lock_guard<std::mutex> lock(clientsMutex);
        clients.erase(std::remove(clients.begin(), clients.end(), client), clients.end());
    }
}

void clientThread(const std::shared_ptr<Client>& client) {
    char buffer[2048];
    std::string pending;
    while (client->alive) {
        const int n = static_cast<int>(recv(client->socket, buffer, sizeof(buffer), 0));
        if (n <= 0) break;
        pending.append(buffer, static_cast<size_t>(n));
        size_t pos = 0;
        while ((pos = pending.find('\n')) != std::string::npos) {
            std::string line = pending.substr(0, pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            pending.erase(0, pos + 1);
            processCommand(client, line);
        }
        if (pending.size() > 8192) pending.clear();
    }
    removeClient(client);
}

void tickLoop() {
    using clock = std::chrono::steady_clock;
    auto last = clock::now();
    for (;;) {
        const auto now = clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        dt = std::max(0.0f, std::min(dt, 0.10f));

        std::vector<std::pair<std::shared_ptr<Client>, std::string>> outgoing;
        {
            std::lock_guard<std::mutex> lock(worldMutex);
            for (auto& roomItem : rooms) {
                Room& room = roomItem.second;
                if (room.started) {
                    room.elapsed += dt;
                    Player* driver = nullptr;
                    for (auto& p : room.players) if (p.second.driver) driver = &p.second;

                    const float targetSpeed = driver ? (7.0f + driver->throttle * 13.0f) : 7.0f;
                    room.speed += (targetSpeed - room.speed) * std::min(1.0f, dt * 1.8f);
                    room.speed = std::max(0.0f, std::min(22.0f, room.speed));
                    const float steer = driver ? driver->steer : 0.0f;
                    room.carX = std::max(-5.0f, std::min(5.0f, room.carX + steer * 5.8f * dt));

                    room.spawnTimer += dt;
                    if (room.spawnTimer > 3.2f && room.monsters.size() < 9) {
                        room.spawnTimer = 0.0f;
                        std::uniform_real_distribution<float> xDist(-4.2f, 4.2f);
                        room.monsters.push_back({xDist(rng), -52.0f, 3.0f});
                    }
                    for (auto& m : room.monsters) {
                        m.z += room.speed * dt * 0.68f;
                        if (m.z > -1.0f && std::fabs(m.x - room.carX) < 2.2f) {
                            room.carHp = std::max(0.0f, room.carHp - 9.0f * dt);
                            room.teamHp = std::max(0.0f, room.teamHp - 3.0f * dt);
                            m.z = -55.0f;
                        }
                    }

                    for (auto& p : room.players) {
                        p.second.pulseCooldown = std::max(0.0f, p.second.pulseCooldown - dt);
                        if (p.second.pulse) {
                            p.second.pulse = false;
                            if (p.second.pulseCooldown > 0.0f) continue;
                            p.second.pulseCooldown = 1.0f;
                            int best = -1;
                            float bestZ = -1000.0f;
                            for (size_t i = 0; i < room.monsters.size(); ++i) {
                                const auto& m = room.monsters[i];
                                if (m.z < -1.5f && m.z > -32.0f &&
                                    std::fabs(m.x - room.carX) < 5.0f && m.z > bestZ) {
                                    best = static_cast<int>(i);
                                    bestZ = m.z;
                                }
                            }
                            if (best >= 0) room.monsters[static_cast<size_t>(best)].hp -= 1.0f;
                            else if (room.bossZ > -65.0f) room.bossHp = std::max(0.0f, room.bossHp - 2.0f);
                        }
                    }
                    room.monsters.erase(std::remove_if(room.monsters.begin(), room.monsters.end(),
                        [](const Monster& m) { return m.hp <= 0.0f || m.z > 8.0f; }), room.monsters.end());

                    if (room.speed < 3.0f) room.bossZ += 2.0f * dt;
                    else room.bossZ -= (room.speed - 3.0f) * 0.12f * dt;
                    room.bossZ = std::max(-125.0f, std::min(-7.0f, room.bossZ));
                    if (room.bossZ > -8.0f) {
                        room.carHp = std::max(0.0f, room.carHp - 12.0f);
                        room.teamHp = std::max(0.0f, room.teamHp - 12.0f);
                        room.bossZ = -105.0f;
                    }
                    if (room.elapsed >= 180.0f || room.carHp <= 0.0f ||
                        room.teamHp <= 0.0f || room.bossHp <= 0.0f) {
                        room.started = false;
                        room.elapsed = std::max(room.elapsed, 180.0f);
                    }
                }

                const std::string state = makeState(room);
                {
                    std::lock_guard<std::mutex> clientsLock(clientsMutex);
                    for (const auto& c : clients) {
                        if (c->alive && c->roomCode == room.code) outgoing.emplace_back(c, state);
                    }
                }
            }
        }
        for (const auto& item : outgoing) {
            if (!sendLine(item.first, item.second)) {
                item.first->alive = false;
                shutdownSocket(item.first->socket);
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}
}

int main(int argc, char** argv) {
#ifdef _WIN32
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2,2), &wsa) != 0) {
        std::cerr << "Winsock initialization failed\n";
        return 1;
    }
#endif
    int port = 5000;
    if (argc > 1) port = std::max(1, std::min(65535, std::atoi(argv[1])));

    Socket listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == BAD_SOCKET) {
        std::cerr << "Cannot create listening socket\n";
        return 1;
    }
    int yes = 1;
#ifdef _WIN32
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
#else
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
#endif
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(static_cast<uint16_t>(port));
    if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
        listen(listener, 32) != 0) {
        std::cerr << "Cannot bind/listen on port " << port << "\n";
        closeSocket(listener);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    std::cout << "Monster Escape server listening on 0.0.0.0:" << port << "\n";
    std::thread(tickLoop).detach();
    for (;;) {
        sockaddr_in peer{};
#ifdef _WIN32
        int peerLen = sizeof(peer);
#else
        socklen_t peerLen = sizeof(peer);
#endif
        Socket s = accept(listener, reinterpret_cast<sockaddr*>(&peer), &peerLen);
        if (s == BAD_SOCKET) continue;
        auto client = std::make_shared<Client>();
        client->socket = s;
        {
            std::lock_guard<std::mutex> lock(clientsMutex);
            clients.push_back(client);
        }
        std::thread(clientThread, client).detach();
    }
}
