#pragma once

#include "enet_library.hpp"
#include "protocol.hpp"
#include <cstring>
#include <memory>
#include <vector>

// GR-101. The picture of a large battle is a few hundred kilobytes, most of it zeros: every
// unit has room for the longest names and the most weapons. Whole, it goes out in some two
// hundred pieces, and one that is lost on the way spoils it. Packed it is about a thirtieth.
// Runs of zeros are taken out first, which is fast, and ENet's own coder packs the rest.
namespace picture_packing {

#pragma pack(push, 1)
struct Header {
    PacketType type = PacketType::PackedPicture;
    uint32_t whole = 0, without_zeros = 0; // Bytes after each step back.
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};
#pragma pack(pop)

// The largest picture there can be. Whatever claims to be more is not one.
inline constexpr size_t MAX_WHOLE = sizeof(SnapshotWireHeader) + MAX_SNAPSHOT_TRACKS * sizeof(TrackState) + MAX_MISSIONS * sizeof(Mission) +
    MAX_AIRCRAFT_ABOARD * sizeof(AircraftAboard) + MAX_SUNK_MARKERS * sizeof(SunkMarker) + MAX_BUOY_MARKS * sizeof(BuoyMark) + MAX_MINE_MARKS * sizeof(MineMark);

// A zero is followed by how many there are, from 1 to 255.
inline std::vector<uint8_t> drop_zeros(const std::vector<uint8_t>& whole) {
    std::vector<uint8_t> out;
    out.reserve(whole.size() / 4 + 16);
    for (size_t i = 0; i < whole.size();) {
        if (whole[i]) { out.push_back(whole[i++]); continue; }
        size_t run = 1;
        while (run < 255 && i + run < whole.size() && !whole[i + run]) ++run;
        out.push_back(0);
        out.push_back(static_cast<uint8_t>(run));
        i += run;
    }
    return out;
}
inline bool restore_zeros(const std::vector<uint8_t>& packed, std::vector<uint8_t>& whole) {
    size_t at = 0;
    for (size_t i = 0; i < packed.size(); ++i) {
        if (packed[i]) {
            if (at == whole.size()) return false;
            whole[at++] = packed[i];
            continue;
        }
        if (++i == packed.size() || packed[i] == 0 || packed[i] > whole.size() - at) return false;
        std::memset(whole.data() + at, 0, packed[i]);
        at += packed[i];
    }
    return at == whole.size();
}

class Packer {
public:
    Packer() : coder_(enet_range_coder_create(), &enet_range_coder_destroy) {}

    // Empty when it cannot be made smaller; then the picture goes as it is.
    std::vector<uint8_t> pack(const std::vector<uint8_t>& whole) {
        if (!coder_ || whole.empty() || whole.size() > MAX_WHOLE) return {};
        auto rest = drop_zeros(whole);
        std::vector<uint8_t> out(sizeof(Header) + rest.size());
        ENetBuffer input{};
        input.data = rest.data();
        input.dataLength = rest.size();
        const size_t size = enet_range_coder_compress(coder_.get(), &input, 1, rest.size(), out.data() + sizeof(Header), rest.size());
        if (!size || sizeof(Header) + size >= whole.size()) return {};
        Header header;
        header.whole = static_cast<uint32_t>(whole.size());
        header.without_zeros = static_cast<uint32_t>(rest.size());
        std::memcpy(out.data(), &header, sizeof(header));
        out.resize(sizeof(Header) + size);
        return out;
    }

    // Empty for anything that is not exactly what pack() makes.
    std::vector<uint8_t> unpack(const uint8_t* data, size_t size) {
        Header header;
        if (!coder_ || size <= sizeof(Header)) return {};
        std::memcpy(&header, data, sizeof(header));
        if (header.type != PacketType::PackedPicture || header.protocol_version != NETWORK_PROTOCOL_VERSION ||
            header.whole > MAX_WHOLE || header.without_zeros > 2 * MAX_WHOLE || !header.whole || !header.without_zeros) return {};
        std::vector<uint8_t> rest(header.without_zeros), whole(header.whole);
        if (enet_range_coder_decompress(coder_.get(), data + sizeof(Header), size - sizeof(Header), rest.data(), rest.size()) != rest.size()) return {};
        return restore_zeros(rest, whole) ? whole : std::vector<uint8_t>{};
    }

private:
    std::unique_ptr<void, void (*)(void*)> coder_;
};

} // namespace picture_packing
