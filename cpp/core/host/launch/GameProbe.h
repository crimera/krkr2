#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <functional>
#include <vector>
namespace krkr::launch {
    std::string Probe(const std::filesystem::path &input,
                      std::string entry = "startup.tjs",
                      const std::function<bool()> &cancel = {},
                      unsigned image = 0);
    // Extracts several metadata images from one archive parse. The returned
    // vector is aligned with `images`; unavailable entries are empty strings.
    std::vector<std::string> ProbeImages(const std::filesystem::path &input,
                                         const std::vector<unsigned> &images);

    enum class KeyState { NotNeeded, Required, Valid };
    // Tests Hxv4 key file contents against an archive. Replaces the
    // process-wide keys, so never call it in a process that runs a game.
    KeyState CheckKey(const std::filesystem::path &archive,
                      const std::vector<std::uint8_t> &key);
} // namespace krkr::launch
