package monsterescape

import java.io.BufferedWriter
import java.net.InetSocketAddress
import java.net.Socket
import kotlin.concurrent.thread

class NetworkClient(
    private val host: String,
    private val port: Int,
    onLine: (String) -> Unit,
    private val onConnected: () -> Unit = {},
    private val onDisconnected: (String) -> Unit = {}
) {
    @Volatile private var lineListener: (String) -> Unit = onLine
    @Volatile private var socket: Socket? = null
    @Volatile private var writer: BufferedWriter? = null
    @Volatile var connected: Boolean = false
        private set

    fun connect(firstCommand: String) = thread(name = "monster-escape-network", isDaemon = true) {
        try {
            val s = Socket()
            s.tcpNoDelay = true
            s.connect(InetSocketAddress(host, port), 7000)
            socket = s
            writer = s.getOutputStream().bufferedWriter(Charsets.UTF_8)
            connected = true
            send(firstCommand)
            onConnected()
            val reader = s.getInputStream().bufferedReader(Charsets.UTF_8)
            while (connected) {
                val line = reader.readLine() ?: break
                lineListener(line)
            }
        } catch (e: Exception) {
            onDisconnected(e.message ?: "Connection failed")
        } finally {
            connected = false
            try { socket?.close() } catch (_: Exception) {}
            socket = null
            writer = null
        }
    }

    fun setListener(listener: (String) -> Unit) { lineListener = listener }

    fun send(command: String) {
        val out = writer ?: return
        synchronized(out) {
            try { out.write(command); out.newLine(); out.flush() }
            catch (e: Exception) { onDisconnected(e.message ?: "Send failed") }
        }
    }

    fun close() {
        connected = false
        try { socket?.close() } catch (_: Exception) {}
    }
}
