import socket
import subprocess
import sys
import time

binary = sys.argv[1]
port = 50677
proc = subprocess.Popen([binary, str(port)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
def recv_line(s, timeout=4):
    s.settimeout(timeout)
    data = b""
    while b"\n" not in data:
        chunk = s.recv(4096)
        if not chunk:
            raise RuntimeError("server closed the connection")
        data += chunk
    line, _, rest = data.partition(b"\n")
    return line.decode("utf-8", "replace").strip(), rest

try:
    time.sleep(0.25)
    a = socket.create_connection(("127.0.0.1", port), timeout=3)
    a.sendall(b"CREATE|TestHost|D\n")
    welcome_a, rest_a = recv_line(a)
    assert welcome_a.startswith("WELCOME|"), welcome_a
    code = welcome_a.split("|")[2]

    b = socket.create_connection(("127.0.0.1", port), timeout=3)
    b.sendall(f"JOIN|{code}|TestGuest|G\n".encode())
    welcome_b, rest_b = recv_line(b)
    assert welcome_b.startswith("WELCOME|"), welcome_b

    a.sendall(b"START\n")
    found_started = False
    deadline = time.time() + 4
    pending = rest_a
    while time.time() < deadline and not found_started:
        if b"\n" in pending:
            line, _, pending = pending.partition(b"\n")
        else:
            chunk = a.recv(4096)
            if not chunk:
                break
            pending += chunk
            continue
        fields = line.decode("utf-8", "replace").strip().split("|")
        if len(fields) >= 14 and fields[0] == "STATE" and fields[3] == "1":
            found_started = True
    assert found_started, "server did not broadcast a started room with two players"
    a.close()
    b.close()
    print("server_smoke: OK")
finally:
    proc.terminate()
    try:
        proc.wait(timeout=2)
    except subprocess.TimeoutExpired:
        proc.kill()
