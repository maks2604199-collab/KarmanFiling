#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct NetEnemy {
    float x = 0.0f;
    float z = -20.0f;
    float hp = 1.0f;
};

struct NetState {
    bool connected = false;
    bool started = false;
    bool isDriver = false;
    int playerCount = 0;
    std::string roomCode;
    std::string phase = "LOBBY";
    std::string status = "Not connected";
    float carX = 0.0f;
    float speed = 0.0f;
    float carHp = 100.0f;
    float teamHp = 100.0f;
    float bossHp = 100.0f;
    float bossZ = -100.0f;
    float elapsed = 0.0f;
    std::vector<NetEnemy> enemies;
    std::vector<std::string> players;
};

class NetClient {
public:
    NetClient() = default;
    ~NetClient();

    NetClient(const NetClient&) = delete;
    NetClient& operator=(const NetClient&) = delete;

    void Connect(const std::string& host, int port, const std::string& code,
                 const std::string& playerName, bool createRoom, bool preferDriver);
    void Disconnect();
    void SendInput(float steer, float throttle, bool pulse);
    void StartMatch();
    NetState Snapshot() const;

private:
    void Worker(std::string host, int port, std::string code,
                std::string name, bool createRoom, bool preferDriver);
    void HandleLine(const std::string& line);
    bool SendLine(const std::string& line);

    mutable std::mutex stateMutex_;
    std::mutex sendMutex_;
    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> connected_{false};
    std::atomic<long long> socket_{-1};
    NetState state_;
};
