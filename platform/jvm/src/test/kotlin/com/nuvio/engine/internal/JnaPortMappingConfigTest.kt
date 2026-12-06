package com.nuvio.engine.internal

import com.nuvio.engine.NuvioEngineConfig
import com.sun.jna.ptr.PointerByReference
import java.lang.reflect.Proxy
import java.nio.file.Files
import kotlin.test.Test
import kotlin.test.assertEquals

/**
 * The application-facing UPnP/NAT-PMP switch must reach the native config. The
 * JNA layer is exercised with a recording stand-in for the native library, so the
 * test also runs where libnuvio_engine is not available.
 */
class JnaPortMappingConfigTest {
    private fun nativeValueSentFor(enablePortMapping: Boolean): Int {
        val root = Files.createTempDirectory("nuvio-port-mapping-config").toFile()
        try {
            var sent: Int? = null
            val library = Proxy.newProxyInstance(
                JnaNativeLibrary::class.java.classLoader,
                arrayOf(JnaNativeLibrary::class.java),
            ) { _, method, args ->
                when (method.name) {
                    "nuvio_engine_create" -> {
                        sent = (args[0] as NativeConfig).enablePortMapping
                        (args[1] as PointerByReference).value = null
                        0
                    }
                    else -> if (method.returnType == Int::class.javaPrimitiveType) 0 else null
                }
            } as JnaNativeLibrary
            JnaNuvioNativeApi(library).create(
                NuvioEngineConfig(
                    dataDirectory = root,
                    cacheDirectory = root,
                    enablePortMapping = enablePortMapping,
                ),
            )
            return checkNotNull(sent) { "nuvio_engine_create was not called" }
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun disabledPortMappingIsSentAsZero() {
        assertEquals(0, nativeValueSentFor(false))
    }

    @Test
    fun enabledPortMappingIsSentAsOne() {
        assertEquals(1, nativeValueSentFor(true))
    }
}
