# MONSTER ESCAPE — C++ 3D co-op project

This is a playable 3D client and an authoritative multiplayer server project. The Android and desktop clients use the same C++ gameplay source.

## Implemented in this project

- 3D road scene, car, roadside forest, checkpoint structure, small creatures and a distant boss silhouette.
- Driver movement with acceleration, braking and steering.
- A non-realistic energy pulse action to repel pursuing creatures.
- Separate vehicle HP and shared team HP.
- Multiplayer TCP server on port `5000`.
- Five-digit room codes, 2–5 players, one driver and up to four support players.
- Server-authoritative room state at 20 updates per second.
- Shared monster positions and room state.
- SHAFT, ROAD and FINISH phases.
- Android landscape client with on-screen controls and touch keypad for server IP / room code.
- GitHub Actions workflows for Linux desktop/server builds and Android APK packaging.

The 3D environment currently uses raylib primitives. The project does not contain a large commercial asset pack, so the first APK will be much smaller than 400 MB. The desired size can only be approached by adding real, optimized art, animations, sound and levels—not by padding the app with empty files.

## Project layout

```text
src/                 C++ raylib client and TCP network client
server/              Dedicated C++ authoritative server
assets/              App icon and Android icon sizes
scripts/             Android build helper
tests/               Multiplayer server smoke test
.github/workflows/    GitHub Actions builds
```

## Build the server on Ubuntu

```bash
sudo apt update
sudo apt install -y cmake g++ make
cmake -S . -B build-server -DENABLE_GAME=OFF -DENABLE_SERVER=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-server --parallel 2
./build-server/me_server 5000
```

The server listens on `0.0.0.0:5000`.

## Run multiplayer over Tailscale

1. Start `me_server` on the host computer.
2. Keep the host computer connected to Tailscale.
3. Each player joins the same Tailscale network.
4. On the host computer, get its Tailscale IPv4 address with `tailscale ip -4`.
5. In the game's lobby, enter that address and choose **CREATE ROOM**.
6. Share the five-digit room code with the other players.
7. Other players enter the same server address and room code, then choose **JOIN ROOM**.
8. The match can start once at least two players are in the room.

Tailscale is not bundled into the APK. Each player installs and signs into it separately. The game server must remain running on a reachable computer; this project does not include public matchmaking or a hosted VPS.

## Build the desktop client

Install raylib's Linux build dependencies, CMake and a C++17 compiler. The CMake configuration fetches raylib 5.5 from its official repository:

```bash
sudo apt install -y cmake g++ make \
  libx11-dev libxrandr-dev libxi-dev libxcursor-dev \
  libxinerama-dev libxkbcommon-dev libgl1-mesa-dev

cmake -S . -B build -DENABLE_GAME=ON -DENABLE_SERVER=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
./build/MonsterEscape
```

Controls:
- WASD / arrow keys: drive (accepted only from the driver)
- Space: energy pulse
- Escape: leave the current room

## Android APK via GitHub Actions

Push this repository to GitHub. The **Build Monster Escape Android APK** workflow compiles the arm64 Android client and uploads an artifact named `MonsterEscape-Android-APK`. Download `MonsterEscape-debug.apk` from the completed workflow's Artifacts section.

The workflow uses raylib's Android makefile and patches it for C++17, modern `javac` and D8. APK generation is performed by GitHub Actions; it has not been run on this local workspace.

## Termux upload

Create a new empty GitHub repository named `Monster-Escape-CPP` under `maks2604199-collab`, then in Termux extract the ZIP and run:

```bash
pkg update -y
pkg install git -y
cd ~/storage/downloads/MonsterEscapeCPP
git init
git add .
git commit -m "Monster Escape C++ 3D multiplayer"
git branch -M main
git remote add origin https://github.com/maks2604199-collab/Monster-Escape-CPP.git
git push -u origin main
```

If Git says that `origin` already exists, use:
```bash
git remote set-url origin https://github.com/maks2604199-collab/Monster-Escape-CPP.git
```

## Current limitations

- The server and desktop client sources are provided, but the client build needs a machine with internet access to fetch raylib.
- The Android CI workflow is configured but has not been executed in this environment. It must complete successfully before an installable APK exists.
- The app currently uses placeholder 3D geometry, not finished photorealistic character/vehicle models or a 400 MB asset library.
- The server supports rooms and gameplay state but does not provide account login, matchmaking discovery, anti-cheat protection, or a permanent internet-hosted backend.
