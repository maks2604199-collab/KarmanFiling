#include "net_client.hpp"
#include "raylib.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace {
enum class Screen { Lobby, Waiting, Game };
Screen screen = Screen::Lobby;
NetClient net;
std::string hostText = "127.0.0.1";
std::string codeText;
std::string playerName = "Survivor";
bool hostFieldSelected = true;
bool codeFieldSelected = false;
float sendAccumulator = 0.0f;
float pulseFlash = 0.0f;
bool lastConnected = false;

bool inside(Rectangle r, Vector2 p) { return CheckCollisionPointRec(p, r); }
bool click(Rectangle r) {
    return IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && inside(r, GetMousePosition());
}
bool down(Rectangle r) {
    return IsMouseButtonDown(MOUSE_BUTTON_LEFT) && inside(r, GetMousePosition());
}
void appendChar(char c) {
    if (hostFieldSelected) {
        if ((c >= '0' && c <= '9') || c == '.') {
            if (hostText.size() < 15) hostText.push_back(c);
        }
    } else if (codeFieldSelected && c >= '0' && c <= '9' && codeText.size() < 5) {
        codeText.push_back(c);
    }
}
void backspace() {
    std::string& target = hostFieldSelected ? hostText : codeText;
    if (!target.empty()) target.pop_back();
}
void drawButton(Rectangle r, const char* text, Color fill, int fontSize = 20) {
    DrawRectangleRounded(r, 0.16f, 8, fill);
    DrawRectangleRoundedLines(r, 0.16f, 8, Color{210,220,235,180});
    int width = MeasureText(text, fontSize);
    DrawText(text, static_cast<int>(r.x + (r.width-width)/2),
             static_cast<int>(r.y + (r.height-fontSize)/2), fontSize, RAYWHITE);
}
bool keyboardOrTouch(Rectangle r) { return click(r); }

void beginConnect(bool create) {
    net.Connect(hostText, 5000, codeText, playerName, create, create);
    screen = Screen::Waiting;
}

void updateLobby() {
    int ch = GetCharPressed();
    while (ch > 0) {
        if (ch >= 32 && ch <= 126) appendChar(static_cast<char>(ch));
        ch = GetCharPressed();
    }
    if (IsKeyPressed(KEY_BACKSPACE)) backspace();
    if (IsKeyPressed(KEY_TAB)) {
        hostFieldSelected = !hostFieldSelected;
        codeFieldSelected = !codeFieldSelected;
    }

    const float w = static_cast<float>(GetScreenWidth());
    const float h = static_cast<float>(GetScreenHeight());
    Rectangle hostRect{w*0.32f,h*0.22f,w*0.36f,48};
    Rectangle codeRect{w*0.32f,h*0.34f,w*0.36f,48};
    if (click(hostRect)) { hostFieldSelected = true; codeFieldSelected = false; }
    if (click(codeRect)) { hostFieldSelected = false; codeFieldSelected = true; }

    const float keyW = std::min(64.0f, w*0.055f);
    const float keyH = 38.0f;
    const float keyStartX = w*0.37f;
    const float keyStartY = h*0.43f;
    const char* keys[12] = {"1","2","3","4","5","6","7","8","9",".","0","DEL"};
    for (int i=0;i<12;i++) {
        int col = i%4, row = i/4;
        Rectangle r{keyStartX+col*(keyW+8),keyStartY+row*(keyH+7),keyW,keyH};
        if (click(r)) {
            if (i == 11) backspace();
            else appendChar(keys[i][0]);
        }
    }

    Rectangle createRect{w*0.30f,h*0.72f,w*0.19f,58};
    Rectangle joinRect{w*0.51f,h*0.72f,w*0.19f,58};
    if (click(createRect)) beginConnect(true);
    if (click(joinRect) && codeText.size() == 5) beginConnect(false);
    if (IsKeyPressed(KEY_ENTER)) {
        if (codeText.size() == 5) beginConnect(false);
        else beginConnect(true);
    }
}

void drawLobby() {
    const float w = static_cast<float>(GetScreenWidth());
    const float h = static_cast<float>(GetScreenHeight());
    DrawRectangleGradientV(0,0,GetScreenWidth(),GetScreenHeight(),
                            Color{10,15,28,255}, Color{45,15,26,255});
    DrawCircle(w*0.80f,h*0.20f,52,Color{160,175,195,70});
    for (int i=0;i<12;i++) {
        float x = static_cast<float>((i*137)%std::max(1,GetScreenWidth()));
        DrawTriangle({x,h},{x+36,h-90},{x+74,h},Color{12,34,32,255});
    }
    DrawText("MONSTER",static_cast<int>(w*0.34f),static_cast<int>(h*0.05f),42,WHITE);
    DrawText("ESCAPE",static_cast<int>(w*0.47f),static_cast<int>(h*0.12f),40,Color{230,50,54,255});
    DrawText("CO-OP SURVIVAL",static_cast<int>(w*0.43f),static_cast<int>(h*0.18f),18,Color{200,210,225,255});

    DrawText("SERVER IP",static_cast<int>(w*0.32f),static_cast<int>(h*0.195f),16,GRAY);
    DrawRectangleRounded({w*0.32f,h*0.22f,w*0.36f,48},0.12f,8,
                         hostFieldSelected ? Color{55,75,105,255} : Color{27,35,51,255});
    DrawText(hostText.c_str(),static_cast<int>(w*0.34f),static_cast<int>(h*0.235f),24,WHITE);

    DrawText("ROOM CODE (5 DIGITS)",static_cast<int>(w*0.32f),static_cast<int>(h*0.315f),16,GRAY);
    DrawRectangleRounded({w*0.32f,h*0.34f,w*0.36f,48},0.12f,8,
                         codeFieldSelected ? Color{55,75,105,255} : Color{27,35,51,255});
    DrawText(codeText.empty() ? "-----" : codeText.c_str(),
             static_cast<int>(w*0.34f),static_cast<int>(h*0.355f),24,WHITE);

    const float keyW = std::min(64.0f, w*0.055f), keyH = 38.0f;
    const float keyStartX = w*0.37f, keyStartY = h*0.43f;
    const char* keys[12] = {"1","2","3","4","5","6","7","8","9",".","0","DEL"};
    for (int i=0;i<12;i++) {
        int col=i%4,row=i/4;
        Rectangle r{keyStartX+col*(keyW+8),keyStartY+row*(keyH+7),keyW,keyH};
        drawButton(r,keys[i],Color{38,48,65,255},17);
    }
    drawButton({w*0.30f,h*0.72f,w*0.19f,58},"CREATE ROOM",Color{135,35,42,255},19);
    drawButton({w*0.51f,h*0.72f,w*0.19f,58},"JOIN ROOM",Color{35,85,110,255},19);
    DrawText("2-5 PLAYERS  |  LANDSCAPE  |  SERVER PORT 5000",
             static_cast<int>(w*0.33f),static_cast<int>(h*0.91f),16,Color{180,190,205,255});
}

void updateWaiting() {
    NetState s = net.Snapshot();
    if (!s.connected && (s.status.find("failed") != std::string::npos ||
                         s.status.find("Cannot") != std::string::npos)) {
        screen = Screen::Lobby;
    }
    if (s.started && s.playerCount >= 2) {
        screen = Screen::Game;
    }
    const float w = static_cast<float>(GetScreenWidth());
    const float h = static_cast<float>(GetScreenHeight());
    if (s.connected && !s.started && s.playerCount >= 2 &&
        click({w*0.40f,h*0.72f,w*0.20f,58})) {
        net.StartMatch();
    }
    if (click({w*0.02f,h*0.04f,120,42})) {
        net.Disconnect();
        screen = Screen::Lobby;
    }
}

void drawWaiting() {
    const float w = static_cast<float>(GetScreenWidth());
    const float h = static_cast<float>(GetScreenHeight());
    NetState s = net.Snapshot();
    DrawRectangleGradientV(0,0,GetScreenWidth(),GetScreenHeight(),
                            Color{9,14,25,255}, Color{44,13,22,255});
    DrawText("ROOM LOBBY",static_cast<int>(w*0.39f),static_cast<int>(h*0.16f),38,WHITE);
    DrawText(("ROOM CODE: " + (s.roomCode.empty() ? "..." : s.roomCode)).c_str(),
             static_cast<int>(w*0.37f),static_cast<int>(h*0.29f),30,Color{245,75,80,255});
    DrawText(TextFormat("PLAYERS: %d / 5",s.playerCount),
             static_cast<int>(w*0.43f),static_cast<int>(h*0.40f),26,WHITE);
    DrawText(s.status.c_str(),static_cast<int>(w*0.36f),static_cast<int>(h*0.50f),18,GRAY);
    if (s.playerCount < 2) {
        DrawText("Waiting for one more teammate...",static_cast<int>(w*0.35f),static_cast<int>(h*0.59f),20,WHITE);
    } else if (!s.started) {
        drawButton({w*0.40f,h*0.72f,w*0.20f,58},"START",Color{135,35,42,255},24);
    }
    drawButton({w*0.02f,h*0.04f,120,42},"BACK",Color{45,50,64,255},18);
}

void drawWorld(const NetState& s, float dt, bool driver, bool pulseDown) {
    pulseFlash = std::max(0.0f, pulseFlash-dt);
    Camera3D cam{};
    cam.position = {s.carX*0.38f, 5.0f, 11.5f};
    cam.target = {s.carX*0.20f, 0.9f, -18.0f};
    cam.up = {0,1,0};
    cam.fovy = 62.0f;
    cam.projection = CAMERA_PERSPECTIVE;

    BeginDrawing();
    ClearBackground(Color{12,17,29,255});
    BeginMode3D(cam);
    DrawPlane({0,-0.08f,-35.0f},{100,180},Color{30,35,40,255});
    DrawCube(Vector3{0,-0.01f,-35.0f},10.5f,0.12f,180.0f,Color{35,37,43,255});
    for (int z=-112; z<12; z+=9) {
        DrawCube(Vector3{0,0.07f,static_cast<float>(z)},0.18f,0.025f,3.4f,Color{210,205,175,255});
    }
    DrawCube(Vector3{-5.3f,0.12f,-35},0.25f,0.22f,180.0f,Color{170,50,44,255});
    DrawCube(Vector3{5.3f,0.12f,-35},0.25f,0.22f,180.0f,Color{170,50,44,255});

    DrawSphere({-25,35,-105},5.5f,Color{155,170,195,255});
    for (int i=0;i<18;i++) {
        const float z = -105.0f + static_cast<float>((i*17)%110);
        for (int side : {-1,1}) {
            const float x = side*(8.5f + static_cast<float>((i*7)%7));
            DrawCylinder({x,0.9f,z},0.18f,0.12f,2.4f,7,Color{75,48,35,255});
            DrawSphere({x,2.8f,z},1.7f,Color{19,55,40,255});
            DrawSphere({x+0.2f,3.8f,z+0.1f},1.2f,Color{24,67,48,255});
        }
    }
    DrawCube(Vector3{12,4,-78},6.0f,8.0f,7.0f,Color{45,48,55,255});
    DrawCube(Vector3{12,8,-78},7.0f,0.3f,8.0f,Color{82,66,54,255});
    // Vehicle
    DrawCube(Vector3{s.carX,0.65f,0.6f},2.6f,1.05f,4.2f,Color{120,28,34,255});
    DrawCube(Vector3{s.carX,1.38f,0.25f},1.7f,0.55f,1.9f,Color{28,39,52,255});
    for (int sx : {-1,1}) for (int sz : {-1,1}) {
        DrawCylinder({s.carX+sx*1.14f,0.36f,0.6f+sz*1.28f},0.43f,0.43f,0.28f,12,BLACK);
    }
    // Small pursuing creatures
    for (const auto& e : s.enemies) {
        DrawSphere({e.x,0.9f,e.z},0.78f,Color{95,26,37,255});
        DrawSphere({e.x-0.2f,1.1f,e.z-0.48f},0.10f,RED);
        DrawSphere({e.x+0.2f,1.1f,e.z-0.48f},0.10f,RED);
    }
    // Distant boss creature - stylized, non-graphic silhouette
    DrawSphere({0,2.8f,s.bossZ},3.4f,Color{50,20,30,255});
    DrawSphere({-0.9f,3.3f,s.bossZ-2.2f},0.26f,Color{255,45,40,255});
    DrawSphere({0.9f,3.3f,s.bossZ-2.2f},0.26f,Color{255,45,40,255});
    if (pulseFlash > 0.0f) DrawSphereWires({s.carX,1.2f,-10.0f},2.4f,12,12,Color{100,225,255,255});
    EndMode3D();

    const int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangle(14,14,430,82,Color{0,0,0,170});
    DrawText("MONSTER ESCAPE",26,22,26,WHITE);
    DrawText(TextFormat("ROOM %s   PLAYERS %d/5",s.roomCode.c_str(),s.playerCount),
             28,56,17,Color{215,225,240,255});
    DrawRectangle(470,20,210,16,Color{60,60,65,255});
    DrawRectangle(470,20,static_cast<int>(210*std::clamp(s.carHp/100.0f,0.0f,1.0f)),16,GREEN);
    DrawText("CAR",470,40,14,WHITE);
    DrawRectangle(710,20,210,16,Color{60,60,65,255});
    DrawRectangle(710,20,static_cast<int>(210*std::clamp(s.teamHp/100.0f,0.0f,1.0f)),16,SKYBLUE);
    DrawText("TEAM",710,40,14,WHITE);
    DrawText(TextFormat("%s   %.0f KM/H",s.phase.c_str(),s.speed*3.0f),sw-270,24,20,WHITE);
    DrawText(TextFormat("BOSS %.0f%%",s.bossHp),sw-170,53,16,Color{255,120,120,255});
    DrawText(driver ? "ROLE: DRIVER" : "ROLE: PULSE OPERATOR",20,sh-35,17,WHITE);

    // Touch controls are also visible on desktop for testing.
    Rectangle left{22.0f,static_cast<float>(sh-128),76.0f,76.0f}, right{108.0f,static_cast<float>(sh-128),76.0f,76.0f};
    Rectangle gas{static_cast<float>(sw-192),static_cast<float>(sh-128),76.0f,76.0f}, brake{static_cast<float>(sw-106),static_cast<float>(sh-128),76.0f,76.0f};
    Rectangle pulse{static_cast<float>(sw-300),static_cast<float>(sh-128),92.0f,76.0f};
    for (Rectangle r : {left,right,gas,brake,pulse}) {
        DrawRectangleRounded(r,0.18f,8,Color{15,20,31,155});
        DrawRectangleRoundedLines(r,0.18f,8,Color{190,205,220,150});
    }
    DrawText("<",left.x+28,left.y+22,30,WHITE);
    DrawText(">",right.x+28,right.y+22,30,WHITE);
    DrawText("GAS",gas.x+18,gas.y+26,20,WHITE);
    DrawText("STOP",brake.x+10,brake.y+26,18,WHITE);
    DrawText("PULSE",pulse.x+14,pulse.y+26,18,Color{130,230,255,255});
    if (pulseDown) DrawCircle(sw/2,sh/2,25,Color{80,210,255,90});
    EndDrawing();
}

void updateGame(float dt) {
    NetState s = net.Snapshot();
    const float w = static_cast<float>(GetScreenWidth());
    const float h = static_cast<float>(GetScreenHeight());

    if (click({18,16,110,38}) || IsKeyPressed(KEY_ESCAPE)) {
        net.Disconnect();
        screen = Screen::Lobby;
        return;
    }

    const bool driver = s.isDriver;
    float steer = 0.0f, throttle = 0.0f;
    if (driver) {
        const bool left = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT) || down({22,h-128,76,76});
        const bool right = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT) || down({108,h-128,76,76});
        const bool gas = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP) || down({w-192,h-128,76,76});
        const bool brake = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN) || down({w-106,h-128,76,76});
        if (left) steer -= 1.0f;
        if (right) steer += 1.0f;
        if (gas) throttle = 1.0f;
        if (brake) throttle = -1.0f;
    }
    const bool pulse = IsKeyDown(KEY_SPACE) || down({w-300,h-128,92,76});
    if (pulse) pulseFlash = 0.12f;

    sendAccumulator += dt;
    if (sendAccumulator >= 0.05f) {
        net.SendInput(steer, throttle, pulse);
        sendAccumulator = 0.0f;
    }
    drawWorld(s,dt,driver,pulse);
}
}

int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(1280,720,"MONSTER ESCAPE");
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);

    while (!WindowShouldClose()) {
        const float dt = GetFrameTime();
        if (screen == Screen::Lobby) {
            updateLobby();
            BeginDrawing();
            drawLobby();
            EndDrawing();
        } else if (screen == Screen::Waiting) {
            updateWaiting();
            BeginDrawing();
            drawWaiting();
            EndDrawing();
        } else {
            updateGame(dt);
        }
    }
    net.Disconnect();
    CloseWindow();
    return 0;
}
