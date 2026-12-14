# Network protocol

TCP line protocol, one command or snapshot per newline. The server is authoritative.

Client to server:
- `CREATE|playerName|D` — create a room and request the driver role.
- `JOIN|fiveDigitCode|playerName|G` — join an existing room as a support player.
- `START` — request match start (server requires at least two players).
- `INPUT|steer|-1..1|throttle|-1..1|pulse|0-or-1` — actual wire format is `INPUT|steer|throttle|pulse`.

Server to client:
- `WELCOME|playerId|roomCode|DRIVER-or-PULSE`
- `ERROR|message`
- `STATE|room|count|started|phase|carX|speed|carHp|teamHp|bossHp|bossZ|elapsed|enemies|roster`

Enemy field: `x,z,hp;x,z,hp;...`
Roster field: `name,role;name,role;...`

The server simulates shared room state at 20 Hz. A single driver owns steering/throttle. Every player may use the energy pulse action. Room capacity is five.
