package com.nuvio.engine

import java.io.File
import java.net.ServerSocket

/** Application-side storage of the BitTorrent port; close the previous engine before changing it. */
internal object PersistentListenPort {
    @Synchronized
    fun resolve(config: NuvioEngineConfig): Int {
        val path = File(config.dataDirectory, "nuvio-engine-state/listen-port")
        if (config.listenPort == 0 && path.exists()) {
            return path.readText().toInt().also { require(it in 1..65535) }
        }
        val port = if (config.listenPort != 0) config.listenPort else ServerSocket(0).use { it.localPort }
        check(path.parentFile!!.isDirectory || path.parentFile!!.mkdirs())
        val temporary = File.createTempFile("listen-port-", ".tmp", path.parentFile)
        try {
            temporary.writeText(port.toString())
            check(temporary.renameTo(path)) { "cannot persist BitTorrent port" }
        } finally {
            temporary.delete()
        }
        return port
    }
}
