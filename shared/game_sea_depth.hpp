#pragma once
// GR-046: how deep the sea is, anywhere, in bands. Server and client read the same file;
// tools/map_import/generate_sea_depths.py makes it and describes its layout.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

// Deeper than from_m, and at most to_m.
struct DepthBand {
    double from_m = 0.0, to_m = 0.0;
    double middle_m() const { return (from_m + to_m) / 2.0; }
};

namespace game_sea_floor {
inline constexpr double LONG_PATH_MIN_M = 2000.0; // No long sonar path works in less water.
inline constexpr double SAMPLE_NM = 2.0;
inline constexpr int MAX_SAMPLES = 60;
}

class SeaDepths {
public:
    static constexpr int WIDTH = 21600, HEIGHT = 10800, PER_DEGREE = 60; // From 180W eastward and 90N southward.
    static constexpr const char* MAP_FILE = "maps/depth/world_depth_bands.bin";

    SeaDepths() = default;
    // Land heights (GR-053) come in the same layout under another name.
    SeaDepths(const char* magic, const char* called) : magic_(magic), called_(called) {}

    bool load(const std::filesystem::path& path, std::string& error) {
        std::ifstream input(path, std::ios::binary);
        if (!input) { error = "cannot open " + path.string(); return false; }
        return read({std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()}, error);
    }

    bool read(std::vector<char> bytes, std::string& error) {
        const auto wrong = [&](const char* what) { error = called_ + ": " + what; return false; };
        if (bytes.size() < 12 || std::memcmp(bytes.data(), magic_.data(), 8) != 0 || number(bytes, 8, 2) != 1) return wrong("not a file of version 1");
        const size_t bands = number(bytes, 10, 2), table = 12 + bands * 2, start = table + (PIECES + 1) * 4;
        if (bands == 0 || bands > 254 || bytes.size() < start) return wrong("the file is cut short");
        std::vector<double> edges{0.0};
        for (size_t i = 0; i < bands; ++i) {
            edges.push_back(static_cast<double>(number(bytes, 12 + i * 2, 2)));
            if (edges.back() <= edges[i]) return wrong("bands out of order");
        }
        std::vector<uint32_t> offsets(PIECES + 1);
        for (size_t i = 0; i <= PIECES; ++i) {
            offsets[i] = number(bytes, table + i * 4, 4);
            if (offsets[i] > bytes.size() - start || offsets[i] % 2 || (i && offsets[i] < offsets[i - 1])) return wrong("damaged");
        }
        // Checked here once, so that reading needs no checks.
        for (size_t i = 0; i < PIECES; ++i) {
            size_t cells = 0;
            for (size_t at = start + offsets[i]; at < start + offsets[i + 1]; at += 2) {
                if (static_cast<uint8_t>(bytes[at]) > bands) return wrong("unknown band");
                cells += static_cast<uint8_t>(bytes[at + 1]);
            }
            if (cells != PIECE) return wrong("damaged");
        }
        edges_ = std::move(edges); offsets_ = std::move(offsets); bytes_ = std::move(bytes); start_ = start;
        return true;
    }

    bool loaded() const { return !bytes_.empty(); }
    size_t band_count() const { return edges_.empty() ? 0 : edges_.size() - 1; }
    DepthBand band(int number) const { return {edges_[static_cast<size_t>(number) - 1], edges_[static_cast<size_t>(number)]}; }

    // The band at a place; nothing without a map. The coastline decides what is sea, so
    // a place the depth data calls inland gets the shallowest band.
    std::optional<DepthBand> at(double latitude, double longitude) const {
        const auto number = number_at(latitude, longitude);
        return number ? std::optional(band(std::max(1, *number))) : std::nullopt;
    }
    // The band's number as the file has it.
    std::optional<int> number_at(double latitude, double longitude) const {
        if (!loaded() || !std::isfinite(latitude) || !std::isfinite(longitude) || std::abs(latitude) > 90.0) return std::nullopt;
        const int row = std::min(HEIGHT - 1, static_cast<int>((90.0 - latitude) * PER_DEGREE));
        const int column = std::min(WIDTH - 1, static_cast<int>((std::remainder(longitude, 360.0) + 180.0) * PER_DEGREE)) % WIDTH;
        int left = column % PIECE;
        for (size_t at = begin_of(row, column / PIECE);; at += 2) {
            left -= static_cast<uint8_t>(bytes_[at + 1]);
            if (left >= 0) continue;
            return static_cast<int>(static_cast<uint8_t>(bytes_[at]));
        }
    }

    // Band numbers of one row, for drawing. Zero is inland.
    void row(int number, std::vector<uint8_t>& out) const {
        out.resize(WIDTH);
        size_t cell = 0;
        for (size_t at = begin_of(number, 0); cell < static_cast<size_t>(WIDTH); at += 2) {
            const size_t run = static_cast<uint8_t>(bytes_[at + 1]);
            std::fill_n(out.begin() + static_cast<std::ptrdiff_t>(cell), run, static_cast<uint8_t>(bytes_[at]));
            cell += run;
        }
    }

private:
    static constexpr int PIECE = 1800;
    static constexpr size_t PIECES = static_cast<size_t>(HEIGHT) * (WIDTH / PIECE);
    size_t begin_of(int row, int piece) const { return start_ + offsets_[static_cast<size_t>(row) * (WIDTH / PIECE) + static_cast<size_t>(piece)]; }
    static uint32_t number(const std::vector<char>& bytes, size_t at, int size) {
        uint32_t value = 0;
        for (int i = 0; i < size; ++i) value |= static_cast<uint32_t>(static_cast<uint8_t>(bytes[at + static_cast<size_t>(i)])) << (8 * i);
        return value;
    }
    std::string magic_ = "HMPDEPTH", called_ = "sea depths";
    std::vector<double> edges_; // Band n lies between n - 1 and n.
    std::vector<uint32_t> offsets_;
    std::vector<char> bytes_;
    size_t start_ = 0;
};
