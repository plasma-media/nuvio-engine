#include "nuvio_engine/file_selection.hpp"

#include <algorithm>
#include <array>
#include <cctype>

namespace nuvio::torrent {
namespace {

// Containers and audio formats a player can open. Disc and camera transport
// streams (.m2ts/.mts/.vob) and common phone/audio formats must be included: a
// file outside this list is treated as auxiliary (subtitles, artwork) by the
// stream scheduler whenever a media stream is active next to it.
constexpr std::array<std::string_view, 36> playable_extensions{
    ".3g2", ".3gp", ".aac", ".ac3", ".asf", ".avi", ".divx", ".dts", ".eac3",
    ".f4v", ".flac", ".flv", ".m2ts", ".m2v", ".m3u8", ".m4a", ".m4v", ".mka",
    ".mkv", ".mov", ".mp3", ".mp4", ".mpeg", ".mpg", ".mts", ".ogg", ".ogv",
    ".opus", ".ts", ".vob", ".vp8", ".wav", ".webm", ".wma", ".wmv", ".mxf",
};

// Files that ride along with a media stream (subtitles, artwork, metadata). Only
// these are demoted to background priority next to an active stream; any other
// file, including one with an unknown extension, is scheduled as media.
constexpr std::array<std::string_view, 27> auxiliary_extensions{
    ".ass", ".bmp", ".cue", ".gif", ".idx", ".jpeg", ".jpg", ".json", ".log",
    ".md", ".nfo", ".pdf", ".png", ".sfv", ".smi", ".srt", ".ssa", ".sub",
    ".sup", ".svg", ".txt", ".url", ".vtt", ".webp", ".xml", ".md5", ".sha1",
};

std::string lowercase(std::string_view value) {
    std::string result(value);
    std::ranges::transform(result, result.begin(), [](const unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return result;
}

std::string_view basename(const std::string_view path) {
    const auto separator = path.find_last_of("/\\");
    return separator == std::string_view::npos ? path : path.substr(separator + 1);
}

std::optional<std::size_t> largest_file(
    const std::vector<TorrentFile>& files,
    const bool playable_only
) {
    std::optional<std::size_t> selected;
    for (std::size_t index = 0; index < files.size(); ++index) {
        if (playable_only && !is_playable_media_path(files[index].path)) {
            continue;
        }
        if (!selected.has_value() || files[index].size > files[*selected].size) {
            selected = index;
        }
    }
    return selected;
}

}

bool is_playable_media_path(const std::string_view path) {
    const auto normalized = lowercase(path);
    return std::ranges::any_of(playable_extensions, [&](const std::string_view extension) {
        return normalized.ends_with(extension);
    });
}

bool is_auxiliary_file_path(const std::string_view path) {
    const auto normalized = lowercase(path);
    return std::ranges::any_of(auxiliary_extensions, [&](const std::string_view extension) {
        return normalized.ends_with(extension);
    });
}

FileSelection select_file(
    const std::vector<TorrentFile>& files,
    const std::optional<std::size_t> requested_index,
    const std::string_view path_or_filename_hint
) {
    if (requested_index && *requested_index >= files.size()) {
        return {std::nullopt, SelectionReason::invalid_index};
    }
    if (files.empty()) {
        return {std::nullopt, SelectionReason::no_files};
    }
    if (!path_or_filename_hint.empty()) {
        const auto normalized_hint = lowercase(path_or_filename_hint);
        for (std::size_t index = 0; index < files.size(); ++index) {
            if (lowercase(files[index].path) == normalized_hint) {
                return {index, SelectionReason::exact_path};
            }
        }
        for (std::size_t index = 0; index < files.size(); ++index) {
            if (lowercase(basename(files[index].path)) == normalized_hint) {
                return {index, SelectionReason::exact_filename};
            }
        }
    }

    if (requested_index.has_value() && *requested_index < files.size()) {
        return {requested_index, SelectionReason::requested_index};
    }

    if (const auto playable = largest_file(files, true); playable.has_value()) {
        return {playable, SelectionReason::largest_playable_file};
    }
    return {largest_file(files, false), SelectionReason::largest_file};
}

}
