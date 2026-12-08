#pragma once
// Online Training's recordings on the wire (lobby Records messages): a
// player's set cut into slices and put back together.

#include "core/lobby.h"

#include <cstdint>
#include <vector>

namespace sfv::lobby {

// The CRC a set goes by in a match (a seat's CRC from an earlier match never
// matches); never 0 (0 means none).
uint32_t RecordsCrc(const std::vector<uint8_t>& bytes, uint64_t matchId);
uint16_t RecordsParts(size_t bytes);
// Slice `part` of player `of`'s set for match `matchId` (`crc`: RecordsCrc's).
Message RecordsSlice(const std::vector<uint8_t>& bytes, uint32_t crc, uint8_t of, uint64_t matchId, uint16_t part);

class RecordsAssembly {
public:
    // Takes a slice; true when it completes the set (all slices, CRC checked).
    // A slice of another set starts that one over.
    bool Add(const Message& m);

    bool Whole() const { return whole_; }

    uint32_t Crc() const { return crc_; }

    uint64_t Match() const { return match_; }

    const std::vector<uint8_t>& Bytes() const { return bytes_; }

private:
    uint32_t crc_ = 0;
    uint64_t match_ = 0;
    uint16_t parts_ = 0, got_ = 0;
    std::vector<std::vector<uint8_t>> slices_;
    std::vector<bool> have_;
    std::vector<uint8_t> bytes_;
    bool whole_ = false;
};

} // namespace sfv::lobby
