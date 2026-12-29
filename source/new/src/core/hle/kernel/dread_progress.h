// SPDX-License-Identifier: GPL-3.0-or-later
// Dread only. Read progress without opening the game files for writing. -A
#pragma once

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>
#include <vector>
#include "common/cityhash.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace Kernel::DreadProgress {

namespace fs = std::filesystem;
inline constexpr u64 Title = 0x010093801237C000ULL;

struct Record {
    u64 fingerprint{};
    fs::file_time_type newest{(fs::file_time_type::min)()};
};

// Missing profiles are valid, e.g. a new game. An unreadable or offline file is
// never interpreted as an empty profile. Ignore userdata (shared preferences).
inline std::optional<Record> Inspect(const fs::path& dir, const u128& account) try {
    Record result{Common::Hash128to64(account)};
    std::vector<char> bytes;
    std::error_code ec;
    const auto local = [](const fs::path& p) {
#ifdef _WIN32
        const auto attributes = GetFileAttributesW(p.c_str());
        return attributes != INVALID_FILE_ATTRIBUTES &&
               !(attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE |
                               FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS));
#else
        return true;
#endif
    };
    const auto status = fs::symlink_status(dir, ec);
    if (status.type() == fs::file_type::not_found) {
        return result;
    }
    if (ec || !fs::is_directory(status) || !local(dir)) {
        return std::nullopt;
    }
    for (const char* name : {"profile0", "profile1", "profile2"}) {
        const auto profile = dir / name;
        const auto kind = fs::symlink_status(profile, ec);
        if (kind.type() == fs::file_type::not_found) {
            continue;
        }
        if (ec || !fs::is_directory(kind) || !local(profile)) {
            return std::nullopt;
        }
        for (const char* file : {"samus.bmssv", "common.bmssv", "pkprfl.bmssv"}) {
            const auto path = profile / file;
            const auto entry = fs::symlink_status(path, ec);
            if (entry.type() == fs::file_type::not_found) {
                continue;
            }
            if (ec || !fs::is_regular_file(entry) || !local(path)) {
                return std::nullopt;
            }
            const auto before = fs::last_write_time(path, ec);
            if (ec) {
                return std::nullopt;
            }
            const auto length = fs::file_size(path, ec);
            if (ec || !length || length > 16 * 1024 * 1024) {
                return std::nullopt;
            }
            bytes.resize(static_cast<std::size_t>(length));
            std::ifstream input(path, std::ios::binary);
            if (!input.read(bytes.data(), static_cast<std::streamsize>(length)) ||
                input.peek() != std::char_traits<char>::eof() || input.bad() ||
                fs::last_write_time(path, ec) != before || ec) {
                return std::nullopt;
            }
            const std::string key = std::string(name) + "/" + file;
            result.fingerprint = Common::CityHash64WithSeed(
                bytes.data(), bytes.size(),
                Common::CityHash64WithSeed(key.data(), key.size(), result.fingerprint));
            result.newest = (std::max)(result.newest, before);
        }
    }
    return result;
} catch (const std::exception&) {
    return {};
}

} // namespace Kernel::DreadProgress
