package com.nuvio.engine

import java.nio.file.Files
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

class PersistentListenPortTest {
    @Test
    fun storesFirstPortAndPassesItOnNextStartup() {
        val root = Files.createTempDirectory("nuvio-listen-port").toFile()
        try {
            val config = NuvioEngineConfig(dataDirectory = root, cacheDirectory = root)
            assertTrue(config.enablePortMapping)
            assertEquals(0, config.listenPort)
            val first = PersistentListenPort.resolve(config)
            assertTrue(first in 1..65535)
            assertEquals(first, PersistentListenPort.resolve(config))
            assertEquals(first.toString(), root.resolve("nuvio-engine-state/listen-port").readText())
            assertEquals(45005, PersistentListenPort.resolve(config.copy(listenPort = 45005)))
            assertEquals(45005, PersistentListenPort.resolve(config))
        } finally {
            root.deleteRecursively()
        }
    }
}
