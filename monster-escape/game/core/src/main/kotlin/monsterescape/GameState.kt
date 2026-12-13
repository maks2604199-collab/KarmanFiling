package monsterescape

data class MonsterInfo(val id: Int, val x: Float, val y: Float, val z: Float, val hp: Int)
data class PlayerInfo(val id: Int, val ammo: Int, val grenades: Int, val mines: Int)

data class GameState(
    val phase: String = "LOBBY", val timeLeft: Int = 420, val carHp: Int = 100, val teamHp: Int = 100,
    val carX: Float = 0f, val carY: Float = 0f, val carZ: Float = 0f,
    val carYaw: Float = 0f, val speed: Float = 0f,
    val bigX: Float = 0f, val bigY: Float = 0f, val bigZ: Float = -20f,
    val monsters: List<MonsterInfo> = emptyList(), val players: List<PlayerInfo> = emptyList()
) {
    companion object {
        fun parse(line: String): GameState? {
            if (!line.startsWith("STATE ")) return null
            val map = line.removePrefix("STATE ").split(';').mapNotNull {
                val at = it.indexOf('='); if (at <= 0) null else it.substring(0, at) to it.substring(at + 1)
            }.toMap()
            fun int(k: String, d: Int) = map[k]?.toIntOrNull() ?: d
            fun float(k: String, d: Float) = map[k]?.toFloatOrNull() ?: d
            fun vector(k: String, d: List<Float>) = map[k]?.split(',')?.mapNotNull { it.toFloatOrNull() }?.takeIf { it.size == 3 } ?: d
            val car = vector("carPos", listOf(0f, 0f, 0f)); val big = vector("bigMonster", listOf(0f, 0f, -20f))
            val monsters = map["monsters"]?.removePrefix("[")?.removeSuffix("]")?.split(',')?.mapNotNull { raw ->
                val p = raw.split(':'); if (p.size == 5) runCatching { MonsterInfo(p[0].toInt(), p[1].toFloat(), p[2].toFloat(), p[3].toFloat(), p[4].toInt()) }.getOrNull() else null
            } ?: emptyList()
            val players = map["players"]?.removePrefix("[")?.removeSuffix("]")?.split(',')?.mapNotNull { raw ->
                val p = raw.split(':'); if (p.size == 4) runCatching { PlayerInfo(p[0].toInt(), p[1].toInt(), p[2].toInt(), p[3].toInt()) }.getOrNull() else null
            } ?: emptyList()
            return GameState(map["phase"] ?: "ROAD", int("time", 420), int("car", 100), int("team", 100), car[0], car[1], car[2], float("carYaw", 0f), float("speed", 0f), big[0], big[1], big[2], monsters, players)
        }
    }
}
