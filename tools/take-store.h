#pragma once

// Host-only, fail-closed WAV publication. There is no filesystem access or
// extra allocation in the synthesizer. Hard links provide no-replace publish
// on the supported host filesystem; do not use this as an SD/FAT implementation.
#include "../firmware/src/sampler.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <type_traits>
#ifdef _WIN32
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace take_store {

using Take = std::array<uint8_t, seed::Sampler::wavSize>;
using Marker = std::array<uint8_t, 16>;
namespace fs = std::filesystem;

enum class Result { Saved, Recovered, Conflict, Pending, Invalid, IoError, PublishedPending };

inline bool canonical(const Take& bytes) {
    seed::Sampler sampler;
    return sampler.readTakeWav(bytes.data(), bytes.size());
}

inline uint32_t checksum(const Take& bytes) {
    // CRC-32/ISO-HDLC detects accidental incomplete or damaged staged data.
    uint32_t crc = 0xffffffffu;
    for (auto b : bytes) {
        crc ^= b;
        for (unsigned i = 0; i < 8; ++i) crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return crc ^ 0xffffffffu;
}

inline Marker marker(const Take& bytes) {
    Marker record{'L','S','T','A','K','E','0','1'};
    const auto crc = checksum(bytes);
    for (unsigned i = 0; i < 4; ++i) {
        record[8 + i] = static_cast<uint8_t>(bytes.size() >> (8*i));
        record[12 + i] = static_cast<uint8_t>(crc >> (8*i));
    }
    return record;
}

inline fs::path pendingPath(const fs::path& target) {
    auto path = target;
    return path += ".ls-pending";
}

inline bool pathAbsent(const fs::path& path) {
    std::error_code ec;
    const auto status = fs::symlink_status(path, ec);
    return status.type() == fs::file_type::not_found &&
           (!ec || ec == std::errc::no_such_file_or_directory);
}

inline bool regular(const fs::path& path) {
    std::error_code ec;
    return fs::is_regular_file(fs::symlink_status(path, ec)) && !ec;
}

inline bool directory(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(fs::symlink_status(path, ec)) && !ec;
}

template<class Bytes>
bool readExact(const fs::path& path, Bytes& bytes) {
    static_assert(std::is_same<typename Bytes::value_type,uint8_t>::value,"raw byte buffer required");
    if (!regular(path)) return false;
    auto* file = std::fopen(path.string().c_str(), "rb");
    if (!file) return false;
    const bool exact = std::fread(bytes.data(), 1, bytes.size(), file) == bytes.size() &&
                       std::fgetc(file) == EOF && !std::ferror(file);
    const bool closed = std::fclose(file) == 0;
    return exact && closed;
}

inline bool syncFile(std::FILE* file) {
    if (std::fflush(file)) return false;
#ifdef _WIN32
    return _commit(_fileno(file)) == 0;
#else
    return fsync(fileno(file)) == 0;
#endif
}

inline bool syncDirectory(const fs::path& path) {
#ifdef _WIN32
    // Directory-entry sync is not provided by this Windows host helper.
    // The file itself is committed above; power-loss durability is unverified.
    (void)path;
    return true;
#else
    const int fd = open(path.string().c_str(), O_RDONLY | O_DIRECTORY);
    if (fd < 0) return false;
    const bool synced = fsync(fd) == 0;
    const bool closed = close(fd) == 0;
    return synced && closed;
#endif
}

inline fs::path parentOf(const fs::path& path) {
    const auto parent = path.parent_path();
    return parent.empty() ? fs::path(".") : parent;
}

template<class Bytes>
bool writeExclusive(const fs::path& path, const Bytes& bytes) {
    static_assert(std::is_same<typename Bytes::value_type,uint8_t>::value,"raw byte buffer required");
    auto* file = std::fopen(path.string().c_str(), "wbx");
    if (!file) return false;
    const bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size() && !std::ferror(file);
    const bool synced = written && syncFile(file);
    const bool closed = std::fclose(file) == 0;
    return written && synced && closed;
}

inline bool readPending(const fs::path& pending, Take& bytes) {
    Marker record{};
    return directory(pending) && readExact(pending / "verified.bin", record) &&
           readExact(pending / "take.wav", bytes) && canonical(bytes) && record == marker(bytes);
}

// Refuse unknown paths before publication as well as during cleanup;
// staging directories are reserved for the transaction's two regular files.
inline bool expectedContents(const fs::path& pending, bool waveRemoved = false) {
    std::error_code ec;
    unsigned entries = 0;
    fs::directory_iterator it(pending, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename();
        if ((name != "verified.bin" && (waveRemoved || name != "take.wav")) || !regular(it->path())) return false;
        ++entries;
    }
    return !ec && entries == (waveRemoved ? 1u : 2u);
}

// Never recursively delete a staging directory. Only remove validated files.
inline bool cleanup(const fs::path& pending, bool waveRemoved = false) {
    if (!expectedContents(pending, waveRemoved)) return false;
    std::error_code ec;
    // Keep the CRC marker until last. If interrupted after unlinking the
    // staged WAV, recovery can still verify the final WAV against the marker.
    if (!waveRemoved && (!fs::remove(pending / "take.wav", ec) || ec || !syncDirectory(pending))) return false;
    if (!fs::remove(pending / "verified.bin", ec) || ec || !fs::remove(pending, ec) || ec) return false;
    return syncDirectory(parentOf(pending));
}

inline Result publish(const fs::path& target, const fs::path& pending, const Take& verified, bool recovery) {
    std::error_code ec;
    // Verify again before publishing. A failed or truncated write never
    // becomes a visible final WAV. Both paths must be on the same filesystem.
    Take check{};
    if (!readPending(pending, check) || check != verified || !expectedContents(pending)) return Result::Invalid;
    if (pathAbsent(target)) {
        fs::create_hard_link(pending / "take.wav", target, ec); // atomic, never replaces
        if (ec && pathAbsent(target)) return Result::Pending;
        if (ec && !recovery) return Result::Conflict;
    } else if (!recovery) return Result::Conflict;
    // Idempotent recovery after a successful link but interrupted cleanup:
    // verify an existing destination and never replace it.
    Take published{};
    if (!readExact(target, published) || published != verified) return Result::Conflict;
    if (!syncDirectory(parentOf(target)) || !cleanup(pending)) return Result::PublishedPending;
    return recovery ? Result::Recovered : Result::Saved;
}

inline Result save(const fs::path& target, const Take& bytes) {
    if (!canonical(bytes) || target.filename().empty()) return Result::Invalid;
    if (!pathAbsent(target)) return Result::Conflict;
    const auto pending = pendingPath(target);
    std::error_code ec;
    if (!fs::create_directory(pending, ec))
        return pathAbsent(pending) ? Result::IoError : Result::Pending;
    // The marker is written only after the raw WAV has been synced and read
    // back bit-for-bit. A crash before the marker leaves an incomplete stage.
    if (!syncDirectory(parentOf(target)) || !writeExclusive(pending / "take.wav", bytes)) return Result::Pending;
    Take check{};
    if (!readExact(pending / "take.wav", check) || check != bytes || !canonical(check)) return Result::Invalid;
    if (!writeExclusive(pending / "verified.bin", marker(bytes)) || !syncDirectory(pending)) return Result::Pending;
    return publish(target, pending, bytes, false);
}

inline Result recover(const fs::path& target) {
    const auto pending = pendingPath(target);
    Take bytes{};
    if (!readPending(pending, bytes)) {
        // A publish that completed but was interrupted between cleanup calls
        // can have a marker alone. It proves the final file without a staged
        // WAV. Do not promote anything or touch a conflicting destination.
        Marker record{};
        if (!directory(pending) || !pathAbsent(pending / "take.wav") ||
            !readExact(pending / "verified.bin", record) ||
            !readExact(target, bytes) || !canonical(bytes) || record != marker(bytes) ||
            !expectedContents(pending, true)) return Result::Invalid;
        if (!syncDirectory(parentOf(target)) || !cleanup(pending, true)) return Result::PublishedPending;
        return Result::Recovered;
    }
    // Re-sync an interrupted marker/stage before attempting recovery.
    auto* wave = std::fopen((pending / "take.wav").string().c_str(), "rb+");
    if (!wave) return Result::Pending;
    const bool waveSynced = syncFile(wave);
    const bool waveClosed = std::fclose(wave) == 0;
    auto* record = std::fopen((pending / "verified.bin").string().c_str(), "rb+");
    if (!record) return Result::Pending;
    const bool recordSynced = syncFile(record);
    const bool recordClosed = std::fclose(record) == 0;
    if (!waveSynced || !waveClosed || !recordSynced || !recordClosed ||
        !syncDirectory(pending) || !syncDirectory(parentOf(pending))) return Result::Pending;
    return publish(target, pending, bytes, true);
}

} // namespace take_store
