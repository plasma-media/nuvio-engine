#include "test_support.hpp"

#include "nuvio_engine/file_selection.hpp"

using nuvio::torrent::SelectionReason;
using nuvio::torrent::TorrentFile;
using nuvio::torrent::select_file;

namespace {

const std::vector<TorrentFile> files{
    {"Show/readme.txt", 100},
    {"Show/S01E01.mkv", 1'000},
    {"Show/S01E02.mkv", 2'000},
    {"Show/poster.jpg", 5'000},
};

}

NUVIO_TEST("exact filename hint wins over a stale requested index") {
    const auto result = select_file(files, 1, "S01E02.mkv");
    NUVIO_EXPECT_EQ(result.index, std::optional<std::size_t>(2));
    NUVIO_EXPECT_EQ(result.reason, SelectionReason::exact_filename);
}

NUVIO_TEST("canonical requested index wins when the hint does not match") {
    const auto result = select_file(files, 1, "missing.mkv");
    NUVIO_EXPECT_EQ(result.index, std::optional<std::size_t>(1));
    NUVIO_EXPECT_EQ(result.reason, SelectionReason::requested_index);
}

NUVIO_TEST("exact torrent path resolves case-insensitively") {
    const auto result = select_file(files, std::nullopt, "show/s01e01.MKV");
    NUVIO_EXPECT_EQ(result.index, std::optional<std::size_t>(1));
    NUVIO_EXPECT_EQ(result.reason, SelectionReason::exact_path);
}

NUVIO_TEST("exact basename resolves a packed episode") {
    const auto result = select_file(files, std::nullopt, "s01e02.mkv");
    NUVIO_EXPECT_EQ(result.index, std::optional<std::size_t>(2));
    NUVIO_EXPECT_EQ(result.reason, SelectionReason::exact_filename);
}

NUVIO_TEST("largest playable file beats a larger non-media file") {
    const auto result = select_file(files, std::nullopt, "");
    NUVIO_EXPECT_EQ(result.index, std::optional<std::size_t>(2));
    NUVIO_EXPECT_EQ(result.reason, SelectionReason::largest_playable_file);
}

NUVIO_TEST("empty metadata produces no selection") {
    const auto result = select_file({}, std::nullopt, "");
    NUVIO_EXPECT_TRUE(!result.index.has_value());
    NUVIO_EXPECT_EQ(result.reason, SelectionReason::no_files);
}

NUVIO_TEST("invalid explicit indices fail even with a matching hint") {
    for (const auto hint : {"", "S01E02.mkv"}) {
        const auto result = select_file(files, 99, hint);
        NUVIO_EXPECT_TRUE(!result.index.has_value());
        NUVIO_EXPECT_EQ(result.reason, SelectionReason::invalid_index);
    }
}

NUVIO_TEST("disc, camera and phone containers count as playable media") {
    for (const auto path : {"BDMV/STREAM/00000.m2ts", "VIDEO_TS/VTS_01_1.VOB", "clip.MTS",
                            "song.m4a", "phone.3gp", "stream.ts", "voice.opus", "a.mka"}) {
        NUVIO_EXPECT_TRUE(nuvio::torrent::is_playable_media_path(path));
    }
    for (const auto path : {"movie.srt", "poster.jpg", "readme.txt", "movie.nfo"}) {
        NUVIO_EXPECT_TRUE(!nuvio::torrent::is_playable_media_path(path));
    }
}

NUVIO_TEST("largest playable file picks a Blu-ray transport stream over a bigger image") {
    const std::vector<TorrentFile> disc{
        {"BDMV/STREAM/00000.m2ts", 4'000},
        {"BDMV/STREAM/00001.m2ts", 9'000},
        {"cover.jpg", 50'000},
    };
    const auto result = select_file(disc, std::nullopt, "");
    NUVIO_EXPECT_EQ(result.index, std::optional<std::size_t>(1));
    NUVIO_EXPECT_EQ(result.reason, SelectionReason::largest_playable_file);
}

NUVIO_TEST("only subtitles, artwork and checksums are auxiliary") {
    for (const auto path : {"movie.srt", "Movie.EN.VTT", "poster.JPG", "readme.txt", "disc.sfv"}) {
        NUVIO_EXPECT_TRUE(nuvio::torrent::is_auxiliary_file_path(path));
    }
    for (const auto path : {"BDMV/STREAM/00000.m2ts", "movie.mkv", "stream.unknownext", "noextension"}) {
        NUVIO_EXPECT_TRUE(!nuvio::torrent::is_auxiliary_file_path(path));
    }
}
