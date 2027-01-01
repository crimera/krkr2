// Based on xp3_inspect.py from capacitor1/xp3hxv4 (GPL-3.0); see CREDITS.md.
// Hxv4 (hashed-name, per-file-filtered XP3) support.
// Key material is never built in: it is read from a user supplied file.
// This module has no engine dependency so that it can be tested standalone.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace krkr::hxv4 {
    // Per-file content filter, applied to uncompressed data.
    class Filter {
    public:
        void Apply(std::uint8_t *data, std::size_t size,
                   std::uint64_t offset) const;

    private:
        friend Filter MakeFilter(std::uint64_t key, unsigned flags);
        struct Part {
            std::uint32_t pos[2]{};
            std::uint8_t mark[2]{};
            std::uint8_t fill{};
        };
        static void ApplyPart(const Part &part, std::uint8_t *data,
                              std::size_t size, std::uint64_t offset);
        Part head, tail;
        std::uint64_t split{};
        std::uint8_t prefix[16]{};
    };

    struct Record {
        std::string name; // "<path hash>/<file hash>", lower-case hex
        unsigned slot; // 0: stored in this archive
        unsigned entry;
        std::uint64_t key;
    };

    // Replaces the process-wide keys. Returns false if the data is malformed.
    bool LoadKeys(const std::vector<std::uint8_t> &data);
    bool HasKeys();

    // Decodes the table an "Hxv4" index chunk points at. False: wrong keys.
    bool DecodeTable(const std::vector<std::uint8_t> &payload, unsigned flags,
                     std::vector<Record> &records);
    Filter MakeFilter(std::uint64_t key, unsigned flags);

    // Names are UTF-16 and already normalized. A path is "" or ends with '/'.
    std::string HashPath(const std::u16string &path);
    std::string HashFile(const std::u16string &file);
    // "dir/file" -> "<path hash>/<file hash>"
    std::string HashName(const std::u16string &name);
} // namespace krkr::hxv4
