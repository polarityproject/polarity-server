#include "core/lobby_records.h"

#include "core/state.h"

#include <algorithm>

namespace sfv::lobby {

uint32_t RecordsCrc(const std::vector<uint8_t>& bytes, uint64_t matchId) {
    const uint32_t crc = Crc32(&matchId, sizeof(matchId), Crc32(bytes.data(), bytes.size()));
    return crc ? crc : 1;
}

uint16_t RecordsParts(size_t bytes) {
    return static_cast<uint16_t>(std::max<size_t>(1, (bytes + kRecordsPerMessage - 1) / kRecordsPerMessage));
}

Message RecordsSlice(const std::vector<uint8_t>& bytes, uint32_t crc, uint8_t of, uint64_t matchId, uint16_t part) {
    Message m;
    m.type = Type::Records;
    m.recordsCrc = crc;
    m.recordsOf = of;
    m.matchId = matchId;
    m.parts = RecordsParts(bytes.size());
    m.part = part;
    const size_t at = std::min(bytes.size(), size_t{part} * kRecordsPerMessage);
    const size_t end = std::min(bytes.size(), at + kRecordsPerMessage);
    m.data.assign(bytes.begin() + static_cast<std::ptrdiff_t>(at), bytes.begin() + static_cast<std::ptrdiff_t>(end));
    return m;
}

bool RecordsAssembly::Add(const Message& m) {
    if (m.type != Type::Records || m.parts == 0 || m.part >= m.parts) return false;
    if (m.recordsCrc != crc_ || m.matchId != match_ || m.parts != parts_) {
        *this = {};
        crc_ = m.recordsCrc;
        match_ = m.matchId;
        parts_ = m.parts;
        slices_.resize(parts_);
        have_.resize(parts_);
    }
    if (whole_ || have_[m.part]) return false;
    have_[m.part] = true;
    slices_[m.part] = m.data;
    if (++got_ < parts_) return false;
    for (const auto& s : slices_) bytes_.insert(bytes_.end(), s.begin(), s.end());
    if (RecordsCrc(bytes_, match_) != crc_) {
        *this = {};
        return false;
    }
    slices_.clear();
    whole_ = true;
    return true;
}

} // namespace sfv::lobby
