import java.io.BufferedWriter
import java.net.ServerSocket
import java.net.Socket
import java.net.SocketException
import java.util.concurrent.ConcurrentHashMap
import kotlin.concurrent.thread
import kotlin.math.abs
import kotlin.random.Random

data class Player(
    val socket: Socket,
    val id: Int,
    val isDriver: Boolean,
    val writer: BufferedWriter
) {
    @Volatile var ammo: Int = 30
    @Volatile var grenades: Int = 3
    @Volatile var mines: Int = 2
}

data class SmallMonster(
    val id: Int,
    var x: Float,
    var y: Float,
    var z: Float,
    var hp: Int = 100
)

data class Mine(var x: Float, var z: Float)

class Room(val code: String) {
    val lock = Any()
    val players = mutableListOf<Player>()
    @Volatile var started = false
    @Volatile var gameOver = false
    var nextMonsterId = 0
    var carHp = 100
    var teamHp = 100
    var timeLeftSec = 7 * 60
    var phase = "SHAFT"
    var gasPressed = false
    var stopSeconds = 0
    var carX = 0f
    var carY = 0f
    var carZ = 0f
    var carYaw = 0f
    var speed = 0f
    var bigX = 0f
    var bigY = 0f
    var bigZ = -20f
    val smallMonsters = mutableListOf<SmallMonster>()
    val mines = mutableListOf<Mine>()
}

object Server {
    private val rooms = ConcurrentHashMap<String, Room>()
    private val random = Random(System.currentTimeMillis())
    private const val CAR_SPEED = 8f
    private const val MAX_LINE_LENGTH = 256

    @JvmStatic
    fun main(args: Array<String>) {
        val port = System.getenv("ME_PORT")?.toIntOrNull()?.takeIf { it in 1..65535 } ?: Protocol.PORT
        println("Monster Escape server starting on 0.0.0.0:$port")
        ServerSocket(port).use { server ->
            while (true) {
                val socket = server.accept()
                socket.tcpNoDelay = true
                thread(name = "client-${socket.inetAddress.hostAddress}", isDaemon = true) {
                    handleClient(socket)
                }
            }
        }
    }

    private fun genCode(): String {
        while (true) {
            val code = random.nextInt(10000, 100000).toString()
            if (!rooms.containsKey(code)) return code
        }
    }

    private fun handleClient(socket: Socket) {
        val reader = socket.getInputStream().bufferedReader(Charsets.UTF_8)
        val writer = socket.getOutputStream().bufferedWriter(Charsets.UTF_8)
        var room: Room? = null
        var player: Player? = null
        try {
            while (true) {
                val line = reader.readLine() ?: break
                if (line.length > MAX_LINE_LENGTH) {
                    send(writer, "${Protocol.ERROR} command_too_long")
                    continue
                }
                val r = room
                val p = player
                when {
                    line == Protocol.CREATE -> {
                        if (room != null) {
                            send(writer, "${Protocol.ERROR} already_in_room")
                            continue
                        }
                        val created = createRoom(socket, writer)
                        room = created.first
                        player = created.second
                        send(writer, "${Protocol.ROOM} ${created.first.code}")
                        send(writer, "YOU ${created.second.id} DRIVER")
                        send(writer, "${Protocol.PLAYERS} 1")
                    }
                    line.startsWith("${Protocol.JOIN} ") -> {
                        if (room != null) {
                            send(writer, "${Protocol.ERROR} already_in_room")
                            continue
                        }
                        val code = line.substringAfter(' ').trim()
                        val target = rooms[code]
                        if (target == null) {
                            send(writer, "${Protocol.ERROR} room_not_found")
                        } else {
                            val joined = synchronized(target.lock) {
                                when {
                                    target.started -> "already_started"
                                    target.gameOver -> "game_over"
                                    target.players.size >= Protocol.MAX_PLAYERS -> "room_full"
                                    else -> {
                                        val newPlayer = Player(socket, nextPlayerId(target), false, writer)
                                        target.players.add(newPlayer)
                                        room = target
                                        player = newPlayer
                                        null
                                    }
                                }
                            }
                            if (joined != null) send(writer, "${Protocol.ERROR} $joined")
                            else {
                                send(writer, Protocol.OK)
                                send(writer, "YOU ${player?.id ?: 1} GUNNER")
                                broadcastPlayers(target)
                            }
                        }
                    }
                    r == null || p == null -> send(writer, "${Protocol.ERROR} not_in_room")
                    else -> handleCommand(r, p, line)
                }
            }
        } catch (_: SocketException) {
            // Normal disconnect.
        } catch (e: Exception) {
            System.err.println("Client error: ${e.message}")
        } finally {
            val r = room
            val p = player
            if (r != null && p != null) {
                var closeRoom = false
                synchronized(r.lock) {
                    r.players.remove(p)
                    if (p.isDriver && !r.gameOver) {
                        r.gameOver = true
                        closeRoom = true
                    } else if (r.players.isEmpty()) {
                        closeRoom = true
                    }
                }
                if (closeRoom) {
                    broadcast(r, "${Protocol.GAMEOVER} LOSE")
                    rooms.remove(r.code, r)
                } else {
                    broadcastPlayers(r)
                }
            }
            try { socket.close() } catch (_: Exception) {}
        }
    }

    private fun createRoom(socket: Socket, writer: BufferedWriter): Pair<Room, Player> {
        while (true) {
            val code = genCode()
            val room = Room(code)
            val driver = Player(socket, 0, true, writer)
            room.players.add(driver)
            if (rooms.putIfAbsent(code, room) == null) return room to driver
        }
    }

    private fun nextPlayerId(room: Room): Int =
        (1..Protocol.MAX_PLAYERS).first { candidate -> room.players.none { it.id == candidate } }

    private fun handleCommand(room: Room, player: Player, command: String) {
        synchronized(room.lock) {
            if (room.gameOver) return
            when (command) {
                Protocol.START -> {
                    if (player.isDriver && !room.started && room.players.size >= 2) {
                        room.started = true
                        broadcast(room, "STARTED")
                        thread(name = "game-${room.code}", isDaemon = true) { startGameLoop(room) }
                    } else if (player.isDriver && room.players.size < 2) {
                        send(player.writer, "${Protocol.ERROR} need_two_players")
                    }
                }
                Protocol.GAS -> if (player.isDriver && room.started) {
                    room.gasPressed = true
                    room.stopSeconds = 0
                }
                Protocol.STOP -> if (player.isDriver && room.started) room.gasPressed = false
                Protocol.TURN_LEFT -> if (player.isDriver && room.started) room.carYaw -= 15f
                Protocol.TURN_RIGHT -> if (player.isDriver && room.started) room.carYaw += 15f
                Protocol.GRENADE -> if (player.isDriver && room.started && player.grenades > 0) {
                    player.grenades--
                    // A grenade clears nearby small monsters in the shared game state.
                    room.smallMonsters.removeAll { dx(it.x, room.carX) < 12f && abs(it.z - room.carZ) < 18f }
                }
                Protocol.MINE -> if (player.isDriver && room.started && player.mines > 0) {
                    player.mines--
                    room.mines.add(Mine(room.carX, room.carZ - 8f))
                }
                Protocol.SHOOT -> if (!player.isDriver && room.started && player.ammo > 0 && room.smallMonsters.isNotEmpty()) {
                    player.ammo--
                    val target = room.smallMonsters.minByOrNull { abs(it.x - room.carX) + abs(it.z - room.carZ) }
                    if (target != null) {
                        target.hp -= 34
                        if (target.hp <= 0) room.smallMonsters.remove(target)
                    }
                }
            }
            Unit
        }
    }

    private fun startGameLoop(room: Room) {
        var tick = 0
        var lastSecond = System.nanoTime()
        while (!room.gameOver && room.timeLeftSec > 0) {
            val startedAt = System.nanoTime()
            synchronized(room.lock) {
                tick++
                val now = System.nanoTime()
                if (now - lastSecond >= 1_000_000_000L) {
                    room.timeLeftSec--
                    lastSecond = now
                }
                room.phase = when {
                    room.timeLeftSec > 5 * 60 -> "SHAFT"
                    room.timeLeftSec > 0 -> "ROAD"
                    else -> "FINISH"
                }

                if (room.gasPressed) {
                    // The road is narrow: leaving its edges sharply reduces speed and damages the car.
                    room.speed = if (abs(room.carX) > 5.5f) 1.2f else CAR_SPEED
                    val rad = Math.toRadians(room.carYaw.toDouble())
                    room.carX += (kotlin.math.sin(rad) * room.speed * 0.05f).toFloat()
                    room.carZ += (kotlin.math.cos(rad) * room.speed * 0.05f).toFloat()
                    if (abs(room.carX) > 5.5f && tick % 20 == 0) room.carHp -= 1
                    room.stopSeconds = 0
                } else {
                    room.speed = 0f
                    if (tick % 20 == 0) room.stopSeconds++
                    if (room.stopSeconds >= 3) {
                        room.stopSeconds = 0
                        room.carHp -= 10
                        room.teamHp -= 10
                    }
                }

                // The large monster follows behind but cannot catch the moving vehicle.
                room.bigZ += ((room.carZ - 15f) - room.bigZ) * 0.05f
                room.bigX += (room.carX - room.bigX) * 0.02f

                if (room.phase == "ROAD" && tick % 60 == 0) {
                    repeat(spawnCount()) {
                        room.smallMonsters.add(
                            SmallMonster(
                                room.nextMonsterId++,
                                room.carX + random.nextFloat() * 10f - 5f,
                                0f,
                                room.carZ + 8f + random.nextFloat() * 14f
                            )
                        )
                    }
                }

                room.smallMonsters.forEach { monster ->
                    monster.x += (room.carX - monster.x) * 0.02f
                    monster.z += (room.carZ - monster.z) * 0.02f
                }

                if (tick % 20 == 0) {
                    room.smallMonsters.forEach {
                        if (random.nextInt(100) < 20) {
                            val damage = random.nextInt(1, 3)
                            if (random.nextBoolean()) room.carHp -= damage else room.teamHp -= damage
                        }
                    }
                }

                val mineIterator = room.mines.iterator()
                while (mineIterator.hasNext()) {
                    val mine = mineIterator.next()
                    val triggered = room.smallMonsters.removeAll {
                        abs(it.x - mine.x) < 2f && abs(it.z - mine.z) < 2f
                    }
                    if (triggered) mineIterator.remove()
                }

                if (room.carHp <= 0 || room.teamHp <= 0) {
                    room.gameOver = true
                } else if (room.timeLeftSec <= 0) {
                    room.phase = "FINISH"
                    room.gameOver = true
                }
            }

            if (room.gameOver) {
                broadcast(room, "${Protocol.GAMEOVER} ${if (room.carHp <= 0 || room.teamHp <= 0) "LOSE" else "WIN"}")
                break
            }
            broadcast(room, "${Protocol.STATE} ${buildState(room)}")
            val elapsedMs = (System.nanoTime() - startedAt) / 1_000_000
            val sleepMs = Protocol.TICK_MS - elapsedMs
            if (sleepMs > 0) Thread.sleep(sleepMs)
        }
    }

    private fun spawnCount(): Int {
        val value = random.nextInt(100)
        return when {
            value < 40 -> 1
            value < 65 -> 2
            value < 80 -> 5
            value < 90 -> 10
            value < 96 -> 20
            else -> 50
        }
    }

    private fun buildState(room: Room): String = synchronized(room.lock) {
        val monsters = room.smallMonsters.joinToString(",") {
            "${it.id}:${fmt(it.x)}:${fmt(it.y)}:${fmt(it.z)}:${it.hp}"
        }
        val players = room.players.joinToString(",") {
            "${it.id}:${it.ammo}:${it.grenades}:${it.mines}"
        }
        "phase=${room.phase};time=${room.timeLeftSec};car=${room.carHp};team=${room.teamHp};" +
            "carPos=${fmt(room.carX)},${fmt(room.carY)},${fmt(room.carZ)};" +
            "carYaw=${fmt(room.carYaw)};speed=${fmt(room.speed)};" +
            "bigMonster=${fmt(room.bigX)},${fmt(room.bigY)},${fmt(room.bigZ)};" +
            "monsters=[$monsters];players=[$players]"
    }

    private fun fmt(value: Float) = String.format(java.util.Locale.US, "%.2f", value)
    private fun dx(a: Float, b: Float) = abs(a - b)

    private fun send(writer: BufferedWriter, message: String) {
        synchronized(writer) {
            try {
                writer.write(message)
                writer.newLine()
                writer.flush()
            } catch (_: Exception) {}
        }
    }

    private fun broadcast(room: Room, message: String) {
        val recipients = synchronized(room.lock) { room.players.toList() }
        recipients.forEach { send(it.writer, message) }
    }

    private fun broadcastPlayers(room: Room) {
        val count = synchronized(room.lock) { room.players.size }
        broadcast(room, "${Protocol.PLAYERS} $count")
    }
}
