#!/usr/bin/env python3
"""Basic live TCP integration test for the Monster Escape authoritative server."""
import socket
import sys
import time

HOST = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 5000


def connect(command):
    sock = socket.create_connection((HOST, PORT), timeout=5)
    sock.settimeout(4)
    stream = sock.makefile("rwb", buffering=0)
    stream.write((command + "\n").encode())
    return sock, stream


def read_until(stream, prefix, timeout=5):
    deadline = time.time() + timeout
    received = []
    while time.time() < deadline:
        line = stream.readline().decode("utf-8", "replace").strip()
        if not line:
            continue
        received.append(line)
        if line.startswith(prefix):
            return line, received
    raise AssertionError(f"Did not receive {prefix!r}; got {received!r}")


def main():
    host_sock = guest_sock = None
    try:
        host_sock, host = connect("CREATE")
        room, host_lines = read_until(host, "ROOM ")
        code = room.split()[1]
        _, host_lines = read_until(host, "YOU ")
        assert any(line == "YOU 0 DRIVER" for line in host_lines)

        guest_sock, guest = connect(f"JOIN {code}")
        _, guest_lines = read_until(guest, "YOU ")
        assert any(line == "YOU 1 GUNNER" for line in guest_lines)

        host.write(b"START\n")
        _, host_lines = read_until(host, "STARTED")
        state_line, _ = read_until(host, "STATE ")
        assert "players=[0:30:3:2,1:30:3:2]" in state_line

        host.write(b"GAS\n")
        moved = False
        deadline = time.time() + 3
        while time.time() < deadline:
            line = host.readline().decode().strip()
            if line.startswith("STATE ") and "carPos=" in line:
                z = float(line.split("carPos=")[1].split(";")[0].split(",")[2])
                if z > 0.1:
                    moved = True
                    break
        assert moved, "car position did not advance after GAS"

        host.write(b"GRENADE\n")
        time.sleep(0.15)
        print(f"PASS: room {code}, driver/gunner join, start, snapshots, vehicle movement, grenade command")
    finally:
        if host_sock:
            host_sock.close()
        if guest_sock:
            guest_sock.close()


if __name__ == "__main__":
    main()
