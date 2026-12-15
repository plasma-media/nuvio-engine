package com.nuvio.engine

import java.io.File
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith

class NuvioEngineConfigTest {
    private fun config(
        mode: NuvioUploadMode = NuvioUploadMode.Unlimited,
        limit: Long = 0,
    ) = NuvioEngineConfig(
        dataDirectory = File("data"),
        cacheDirectory = File("cache"),
        uploadMode = mode,
        uploadLimitBytesPerSecond = limit,
    )

    @Test
    fun defaultConfigurationIsValid() {
        val configuration = config()
        configuration.validate()
        assertEquals(NuvioTorrentProfile.Balanced, configuration.torrentProfile)
        assertEquals(NuvioStorageMode.Disk, configuration.storageMode)
        assertEquals(256L * 1024L * 1024L, configuration.memoryStorageCapacityBytes)
    }

    @Test
    fun limitedUploadRequiresPositiveRate() {
        assertFailsWith<IllegalArgumentException> {
            config(NuvioUploadMode.Limited, 0).validate()
        }
    }

    @Test
    fun unlimitedUploadRejectsStoredRate() {
        assertFailsWith<IllegalArgumentException> {
            config(NuvioUploadMode.Unlimited, 1024).validate()
        }
    }

    @Test
    fun platformRangesAreValidatedBeforeJni() {
        assertFailsWith<IllegalArgumentException> {
            config().copy(listenPort = 65_536).validate()
        }
        assertFailsWith<IllegalArgumentException> {
            config().copy(warmTorrentTimeoutMilliseconds = -1).validate()
        }
        assertFailsWith<IllegalArgumentException> {
            config().copy(memoryStorageCapacityBytes = 0).validate()
        }
    }

    @Test
    fun explicitTlsBundleMustBeARegularNonEmptyFile() {
        assertFailsWith<IllegalArgumentException> {
            config().copy(tlsCaBundle = File("missing-ca.pem")).validate()
        }
    }

    @Test
    fun streamProgressRatiosAreBounded() {
        val stats = NuvioStreamStats(
            fileIndex = 0,
            fileSize = 100,
            contiguousReadyBytes = 25,
            verifiedFileBytes = 150,
            deliveredBytes = 10,
        )
        assertEquals(0.25f, stats.bufferProgress)
        assertEquals(1f, stats.fileProgress)
    }

    @Test
    fun torrentStatsParsingMapsNativeValues() {
        val parsed = NuvioEngine.parseTorrentStats(
            longArrayOf(
                0L,
                NuvioTorrentState.Downloading.nativeValue.toLong(),
                12L,
                5L,
                40L,
                9L,
                1_500_000L,
                250_000L,
                8_000_000L,
                1_000_000L,
                1L,
            ),
        )
        assertEquals(NuvioTorrentState.Downloading, parsed.state)
        assertEquals(12, parsed.connectedPeers)
        assertEquals(5, parsed.connectedSeeds)
        assertEquals(40, parsed.knownPeers)
        assertEquals(9, parsed.connectCandidates)
        assertEquals(1_500_000L, parsed.downloadRateBytesPerSecond)
        assertEquals(250_000L, parsed.uploadRateBytesPerSecond)
        assertEquals(8_000_000L, parsed.totalPayloadDownloadBytes)
        assertEquals(1_000_000L, parsed.totalPayloadUploadBytes)
        assertEquals(true, parsed.hasMetadata)
    }

    @Test
    fun torrentStatsParsingRejectsUnexpectedLengthAndMapsUnknownState() {
        assertFailsWith<IllegalArgumentException> {
            NuvioEngine.parseTorrentStats(longArrayOf(0L, 1L))
        }
        val parsed = NuvioEngine.parseTorrentStats(
            longArrayOf(0L, 999L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L, 0L),
        )
        assertEquals(NuvioTorrentState.Unknown, parsed.state)
        assertEquals(false, parsed.hasMetadata)
    }
}
