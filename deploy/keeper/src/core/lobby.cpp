#include "core/lobby.h"

#include <algorithm>
#include <cstring>

namespace sfv::lobby {

namespace {

class Out {
public:
    std::vector<uint8_t> b;

    template <typename T>
    void Put(T v) {
        const auto* p = reinterpret_cast<const uint8_t*>(&v);
        b.insert(b.end(), p, p + sizeof(T));
    }
};

class In {
public:
    In(const uint8_t* p, size_t n) : p_(p), end_(p + n) {}

    bool ok = true;

    bool AtEnd() const { return p_ >= end_; }

    template <typename T>
    T Get() {
        T v{};
        if (size_t(end_ - p_) < sizeof(T)) {
            ok = false;
            return v;
        }
        std::memcpy(&v, p_, sizeof(T));
        p_ += sizeof(T);
        return v;
    }

private:
    const uint8_t* p_;
    const uint8_t* end_;
};

void PutPlayer(Out& o, const PlayerSetup& p) {
    o.Put(p.character);
    o.Put(p.costume);
    o.Put(p.color);
    o.Put(p.vskill);
    o.Put(p.vtrigger);
    o.Put(p.comment);
    o.Put(p.variation);
    o.Put(p.version);
}

PlayerSetup GetPlayer(In& in) {
    PlayerSetup p;
    p.character = in.Get<uint32_t>();
    p.costume = in.Get<uint16_t>();
    p.color = in.Get<uint8_t>();
    p.vskill = in.Get<uint8_t>();
    p.vtrigger = in.Get<uint8_t>();
    p.comment = in.Get<uint8_t>();
    p.variation = in.Get<uint8_t>();
    p.version = in.Get<int16_t>();
    return p;
}

void PutSetup(Out& o, const MatchSetup& s) {
    for (const auto& p : s.players) PutPlayer(o, p);
    o.Put(s.stage);
    o.Put(s.stageVariant);
    o.Put(s.roundsToWin);
    o.Put(s.timerSeconds);
    o.Put(s.seed);
    for (int i = 0; i < kNumPlayers; i++) o.Put(s.wins[i]);
    for (int i = 0; i < kNumPlayers; i++) o.Put(s.streaks[i]);
}

MatchSetup GetSetup(In& in) {
    MatchSetup s;
    for (auto& p : s.players) p = GetPlayer(in);
    s.stage = in.Get<uint16_t>();
    s.stageVariant = in.Get<uint8_t>();
    s.roundsToWin = in.Get<uint8_t>();
    s.timerSeconds = in.Get<uint16_t>();
    s.seed = in.Get<uint64_t>();
    for (int i = 0; i < kNumPlayers; i++) s.wins[i] = in.Get<uint16_t>();
    for (int i = 0; i < kNumPlayers; i++) s.streaks[i] = in.Get<uint16_t>();
    return s;
}

void PutName(Out& o, const std::string& name, size_t max = kMaxName) {
    // Cut between characters, not inside a UTF-8 sequence.
    size_t n = std::min(name.size(), max);
    while (n > 0 && n < name.size() && (static_cast<unsigned char>(name[n]) & 0xC0) == 0x80) n--;
    o.Put(static_cast<uint8_t>(n));
    o.b.insert(o.b.end(), name.begin(), name.begin() + n);
}

std::string GetName(In& in, size_t max = kMaxName) {
    const uint8_t n = in.Get<uint8_t>();
    if (n > max) in.ok = false;
    std::string s;
    for (uint8_t i = 0; i < n && in.ok; i++) s += static_cast<char>(in.Get<uint8_t>());
    return s;
}

void PutSeat(Out& o, const Seat& s, bool withName) {
    if (withName) PutName(o, s.name);
    o.Put(static_cast<uint8_t>(int(s.present) | int(s.hasPick) << 1 | int(s.ready) << 2 | int(s.preloaded) << 3));
    PutPlayer(o, s.pick);
    o.Put(static_cast<uint8_t>(s.choice));
    o.Put(s.wins);
    o.Put(s.inputDelay);
    o.Put(s.fps);
    o.Put(static_cast<uint8_t>(s.link));
    o.Put(s.screen);
    o.Put(s.row);
    o.Put(s.hover);
    o.Put(s.recordsCrc);
    o.Put(s.recordsHave);
}

Seat GetSeat(In& in, bool withName) {
    Seat s;
    if (withName) s.name = GetName(in);
    const uint8_t flags = in.Get<uint8_t>();
    s.present = flags & 1;
    s.hasPick = flags & 2;
    s.ready = flags & 4;
    s.preloaded = flags & 8;
    s.pick = GetPlayer(in);
    s.choice = static_cast<Choice>(in.Get<uint8_t>());
    s.wins = in.Get<uint16_t>();
    s.inputDelay = in.Get<uint8_t>();
    s.fps = in.Get<uint8_t>();
    s.link = static_cast<Link>(in.Get<uint8_t>());
    s.screen = in.Get<uint8_t>();
    s.row = in.Get<uint8_t>();
    s.hover = in.Get<uint32_t>();
    s.recordsCrc = in.Get<uint32_t>();
    s.recordsHave = in.Get<uint32_t>();
    return s;
}

void PutClock(Out& o, const Message& m) {
    o.Put(m.time);
    o.Put(m.echo);
    o.Put(m.echoAge);
}

void GetClock(In& in, Message& m) {
    m.time = in.Get<uint32_t>();
    m.echo = in.Get<uint32_t>();
    m.echoAge = in.Get<uint16_t>();
}

} // namespace

std::vector<uint8_t> Encode(const Message& m) {
    Out o;
    o.Put(kMagic);
    o.Put(m.protocol);
    o.Put(static_cast<uint8_t>(m.type));
    switch (m.type) {
        case Type::Hello:
            o.Put(m.nonce);
            o.Put(m.build);
            o.Put(static_cast<uint8_t>(m.role));
            PutName(o, m.name);
            o.Put(static_cast<uint8_t>(m.reports));
            o.Put(m.seatToken);
            break;
        case Type::Accept:
            o.Put(static_cast<uint8_t>(m.role));
            PutName(o, m.name);
            o.Put(static_cast<uint8_t>(m.reports));
            break;
        case Type::PlayerState:
            PutClock(o, m);
            PutSeat(o, m.seat, false);
            break;
        case Type::SessionState:
            PutClock(o, m);
            for (const Seat& seat : m.seats) PutSeat(o, seat, true);
            o.Put(static_cast<uint8_t>(m.phase));
            o.Put(m.played);
            o.Put(m.spectators);
            o.Put(m.stage);
            o.Put(static_cast<uint8_t>(m.stageLocked));
            o.Put(m.matchId);
            break;
        case Type::Inputs:
            o.Put(m.matchId);
            o.Put(m.first);
            o.Put(static_cast<uint16_t>(m.frames.size()));
            for (const FrameRecord& f : m.frames) {
                for (PackedInput p : f.inputs.p) o.Put(p);
                o.Put(f.checksum);
            }
            break;
        case Type::InputsAck:
            o.Put(m.matchId);
            o.Put(m.first);
            o.Put(m.playedTo);
            o.Put(static_cast<uint8_t>(m.decided));
            break;
        case Type::Matches: {
            const size_t n = std::min(m.matches.size(), kMatchesPerMessage);
            o.Put(static_cast<uint8_t>(n));
            for (size_t i = 0; i < n; i++) {
                const MatchEntry& e = m.matches[i];
                o.Put(e.id);
                PutSetup(o, e.setup);
                o.Put(e.frames);
                o.Put(static_cast<uint8_t>(e.finished));
                o.Put(e.winner);
            }
            // After the entries: builds before M5 stop reading there.
            o.Put(m.sliceAt);
            o.Put(m.sliceOf ? m.sliceOf : static_cast<uint8_t>(n));
            break;
        }
        case Type::Welcome:
            o.Put(m.matchId);
            PutSetup(o, m.setup);
            o.Put(m.inputDelay);
            o.Put(m.predictionWindow);
            break;
        case Type::Reject:
            o.Put(static_cast<uint8_t>(m.reason));
            break;
        case Type::Loaded:
            o.Put(m.matchId);
            PutSetup(o, m.setup);
            o.Put(m.stateChecksum);
            break;
        case Type::Bye:
            PutName(o, m.text, kMaxText);
            o.Put(static_cast<uint8_t>(m.forfeit));
            break;
        case Type::Records: {
            const size_t n = std::min(m.data.size(), kRecordsPerMessage);
            o.Put(m.recordsCrc);
            o.Put(m.part);
            o.Put(m.parts);
            o.Put(m.recordsOf);
            o.Put(m.matchId);
            o.Put(static_cast<uint16_t>(n));
            o.b.insert(o.b.end(), m.data.begin(), m.data.begin() + static_cast<std::ptrdiff_t>(n));
            break;
        }
    }
    return std::move(o.b);
}

std::optional<Message> Decode(const uint8_t* data, size_t len) {
    In in(data, len);
    if (in.Get<uint32_t>() != kMagic) return std::nullopt;
    Message m;
    m.protocol = in.Get<uint16_t>();
    m.type = static_cast<Type>(in.Get<uint8_t>());
    if (!in.ok) return std::nullopt;
    if (m.protocol != kProtocol) {
        // Still a message; the receiver answers ProtocolMismatch.
        return m;
    }
    switch (m.type) {
        case Type::Hello:
            m.nonce = in.Get<uint16_t>();
            m.build = in.Get<uint64_t>();
            m.role = static_cast<Role>(in.Get<uint8_t>());
            m.name = GetName(in);
            m.reports = in.Get<uint8_t>() != 0;
            m.seatToken = in.Get<uint64_t>();
            break;
        case Type::Accept:
            m.role = static_cast<Role>(in.Get<uint8_t>());
            m.name = GetName(in);
            m.reports = in.Get<uint8_t>() != 0;
            break;
        case Type::PlayerState:
            GetClock(in, m);
            m.seat = GetSeat(in, false);
            break;
        case Type::SessionState:
            GetClock(in, m);
            for (Seat& seat : m.seats) seat = GetSeat(in, true);
            m.phase = static_cast<SessionPhase>(in.Get<uint8_t>());
            m.played = in.Get<uint16_t>();
            m.spectators = in.Get<uint8_t>();
            m.stage = in.Get<uint16_t>();
            m.stageLocked = in.Get<uint8_t>() != 0;
            m.matchId = in.Get<uint64_t>();
            break;
        case Type::Inputs: {
            m.matchId = in.Get<uint64_t>();
            m.first = in.Get<uint32_t>();
            const uint16_t n = in.Get<uint16_t>();
            if (n > kInputsPerMessage) return std::nullopt;
            for (uint16_t i = 0; i < n && in.ok; i++) {
                FrameRecord& f = m.frames.emplace_back();
                for (PackedInput& p : f.inputs.p) p = in.Get<PackedInput>();
                f.checksum = in.Get<uint32_t>();
            }
            break;
        }
        case Type::InputsAck:
            m.matchId = in.Get<uint64_t>();
            m.first = in.Get<uint32_t>();
            if (!in.AtEnd()) {
                m.playedTo = in.Get<uint32_t>();
                m.decided = in.Get<uint8_t>() != 0;
            }
            break;
        case Type::Matches: {
            const uint8_t n = in.Get<uint8_t>();
            if (n > kKeptMatches) return std::nullopt;
            for (uint8_t i = 0; i < n && in.ok; i++) {
                MatchEntry& e = m.matches.emplace_back();
                e.id = in.Get<uint64_t>();
                e.setup = GetSetup(in);
                e.frames = in.Get<uint32_t>();
                e.finished = in.Get<uint8_t>() != 0;
                e.winner = in.Get<int8_t>();
            }
            if (!in.ok) break;
            if (in.AtEnd()) {
                m.sliceAt = 0;
                m.sliceOf = n;
            } else {
                m.sliceAt = in.Get<uint8_t>();
                m.sliceOf = in.Get<uint8_t>();
                if (m.sliceOf > kKeptMatches || m.sliceAt + n > m.sliceOf) return std::nullopt;
            }
            break;
        }
        case Type::Welcome:
            m.matchId = in.Get<uint64_t>();
            m.setup = GetSetup(in);
            m.inputDelay = in.Get<uint8_t>();
            m.predictionWindow = in.Get<uint8_t>();
            break;
        case Type::Reject:
            m.reason = static_cast<RejectReason>(in.Get<uint8_t>());
            break;
        case Type::Loaded:
            m.matchId = in.Get<uint64_t>();
            m.setup = GetSetup(in);
            m.stateChecksum = in.Get<uint32_t>();
            break;
        case Type::Bye:
            m.text = GetName(in, kMaxText);
            m.forfeit = in.Get<uint8_t>() != 0;
            break;
        case Type::Records: {
            m.recordsCrc = in.Get<uint32_t>();
            m.part = in.Get<uint16_t>();
            m.parts = in.Get<uint16_t>();
            m.recordsOf = in.Get<uint8_t>();
            m.matchId = in.Get<uint64_t>();
            const uint16_t n = in.Get<uint16_t>();
            if (n > kRecordsPerMessage || m.parts == 0 || m.parts > kMostRecordSlices || m.part >= m.parts || m.recordsOf >= kNumPlayers) {
                return std::nullopt;
            }
            for (uint16_t i = 0; i < n && in.ok; i++) m.data.push_back(in.Get<uint8_t>());
            break;
        }
        default:
            return std::nullopt;
    }
    if (!in.ok) return std::nullopt;
    return m;
}

} // namespace sfv::lobby
