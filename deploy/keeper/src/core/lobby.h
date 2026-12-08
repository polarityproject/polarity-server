#pragma once
// Messages exchanged on the control channel: joining a session (any number
// of matches between the same two players, watched by up to 8 spectators),
// its lobby, and the loading of each match.
//
//   joiner -> host   Hello         the code's nonce (UDP), build fingerprint,
//                                  wanted role (player or spectator), name
//   host -> joiner   Accept        the role given (a full player seat makes a
//                                  player a spectator) and the host's name
//   host -> joiner   Reject        wrong code, different build, busy, ...
//   player -> host   PlayerState   pick, ready, characters preloaded, choice
//                                  after a match (rematch, character select),
//                                  input delay, frame rate, wired or Wi-Fi
//   host -> all      SessionState  both players' names, picks, ready flags,
//                                  choices, the session score and phase
//   host -> all      Welcome       start a match: its id and setup
//   all -> host      Loaded        battle created and frozen at frame 0, with
//                                  the setup the game actually loaded and the
//                                  checksum of the frozen state (the match
//                                  starts only when it equals the host's)
//   host -> spec     Inputs        confirmed inputs of both players, with the
//                                  host's checksum of each frame
//   spec -> host     InputsAck     the next frame the spectator needs
//   player -> player Records       online Training: a player's recordings for
//   host -> spec                   the dummy's character, in slices, until the
//                                  other side's seat says it holds them (the
//                                  host sends both players' to spectators)
//   all              Bye           leaving
//
// PlayerState and SessionState are sent every 250 ms whatever changed (they
// are the heartbeat too, and carry timestamps for the round trip); Hello and
// Loaded are repeated until answered: the transport may drop any of them.
//
// Each side builds frame 0 itself; no game state crosses the channel. Types
// 6 to 8 were the frozen-state copy (protocols up to 16): unused, refused.

#include "core/game.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sfv::lobby {

constexpr uint32_t kMagic = 0x4E564653; // "SFVN"
constexpr uint16_t kProtocol = 19;      // 7: names up to 96 bytes of UTF-8; 8: the match list for spectators; 9: the stage lock;
                                        // 11: whether each side sends desync reports; 13: each player's character version;
                                        // 14: the rooms branch (0.3.0-rooms.N), so its builds and 0.2.x refuse each other
                                        // (12 was its number before main took 13; a main bump past 13 takes 15): the seat
                                        // token in Hello; 16: the rooms branch's room titles (SFV's lounge comments, the
                                        // keeper's room request and public list; 15 stays main's next); 17: no frozen-state
                                        // copy (types 6-8 and Loaded's reconciled flag gone); 18: one player's Start skips
                                        // the presentation (sim 14); 19: online Training's recordings (Records,
                                        // the seats' records CRCs)
// Message size limits: under Weyvelength's 1024-byte datagrams.
constexpr size_t kInputsPerMessage = 60;
// Bytes of a Records slice, and the most slices a set may take.
constexpr size_t kRecordsPerMessage = 800;
constexpr size_t kMostRecordSlices = 1400;
// The session's matches a host keeps for spectators (streams and starting
// checksums): a table's set of first to 20 has up to 39 games, and a late viewer
// starts at its first (M5). The list goes out in slices of
// kMatchesPerMessage (about 60 bytes an entry: one datagram), each with its
// place in the list (Message::sliceAt, sliceOf).
constexpr size_t kKeptMatches = 40;
constexpr size_t kMatchesPerMessage = 12; // also what builds before M5 accept in one
// Bytes of UTF-8: a 32-character Steam name in Japanese takes up to 96.
constexpr size_t kMaxName = 96;
constexpr size_t kMaxText = 200;          // a Bye's reason
constexpr uint16_t kAnyStage = 0xFFFF;    // whatever the game has prepared
constexpr uint16_t kRandomStage = 0xFFFE; // a random stage per match

enum class Type : uint8_t {
    Hello = 1,
    Welcome = 2,
    Reject = 3,
    Loaded = 4,
    Bye = 5,
    Accept = 9,
    PlayerState = 10,
    SessionState = 11,
    Inputs = 12,
    InputsAck = 13,
    Matches = 14,
    Records = 15,
};
enum class RejectReason : uint8_t {
    WrongCode = 1,
    BuildMismatch = 2,
    Busy = 3,
    ProtocolMismatch = 4,
    NoSpectators = 5,
    ViaKeeper = 6, // a table set: viewers watch in the keeper's relay room, not here
};
enum class Role : uint8_t { Player = 0,
                            Spectator = 1 };
// A player's answer to the post-match menu.
enum class Choice : uint8_t { None = 0,
                              Rematch = 1,
                              CharacterSelect = 2 };
enum class SessionPhase : uint8_t { Lobby = 0,
                                    Match = 1,
                                    PostMatch = 2 };
// How a player's machine is connected (its default route's adapter).
enum class Link : uint8_t { Unknown = 0,
                            Wired = 1,
                            WiFi = 2 };

// One player as the session sees it.
struct Seat {
    std::string name;
    bool present = false; // the seat is taken
    bool hasPick = false;
    PlayerSetup pick;
    bool ready = false;
    bool preloaded = false; // both players' characters are in this game's cache
    Choice choice = Choice::None;
    uint16_t wins = 0;      // matches won this session
    uint8_t inputDelay = 0; // the player's own input delay (frames)
    uint8_t fps = 0;        // rendered frames per second, as last measured
    Link link = Link::Unknown;
    // Where the player is on their own select screen, so the others' screens
    // follow it: 0 not there (or not known), 1 the character grid, 2 their
    // loadout. On the grid, the character under their cursor (a packed code;
    // 0 the random tile); in the loadout, the row they are on.
    uint8_t screen = 0;
    uint8_t row = 0;
    uint32_t hover = 0;
    // Online Training: the CRC of the player's own recordings for the dummy's
    // character, and of the other player's ones it holds whole (0: none).
    uint32_t recordsCrc = 0;
    uint32_t recordsHave = 0;
};

// A match of the session a spectator can watch (Matches, oldest first).
struct MatchEntry {
    uint64_t id = 0;
    MatchSetup setup;
    uint32_t frames = 0;   // confirmed frames the host has of it
    bool finished = false; // decided (or left)
    int8_t winner = -1;    // 0 P1, 1 P2, -1 not known
    bool operator==(const MatchEntry&) const = default;
};

// One confirmed frame for spectators.
struct FrameRecord {
    FrameInputs inputs;
    uint32_t checksum = 0; // the host's; 0: not compared (after the outcome)
};

struct Message {
    Type type = Type::Hello;
    uint16_t protocol = kProtocol;
    // Hello
    uint16_t nonce = 0;
    uint64_t build = 0;
    Role role = Role::Player; // Hello: wanted; Accept: given
    std::string name;         // Hello: the joiner's; Accept: the host's
    bool reports = false;     // Hello, Accept: the sender sends desync reports (report_upload.h)
    uint64_t seatToken = 0;   // Hello: the P2 seat's token from the joiner's ticket (match_ticket.h); 0: none
    // Bye: the sender gives up the table set it was playing (match_ticket.h):
    // the other player wins it.
    bool forfeit = false;
    // PlayerState (the sender's seat; its name and wins are not used)
    Seat seat;
    // PlayerState, SessionState: heartbeat timestamps (ms, the sender's clock)
    // and the last one received from the other side, with how long ago.
    uint32_t time = 0;
    uint32_t echo = 0;
    uint16_t echoAge = 0;
    // SessionState
    Seat seats[kNumPlayers];
    SessionPhase phase = SessionPhase::Lobby;
    uint16_t played = 0; // matches finished this set (a table's next set starts over), else session
    uint8_t spectators = 0;
    uint16_t stage = kAnyStage; // the host's stage rule: a stage table index, kRandomStage or kAnyStage
    bool stageLocked = false;   // the host confirmed the stage: on to character select
    // Welcome: the agreed setup; Loaded: the setup the game loaded
    MatchSetup setup;
    uint8_t inputDelay = 2; // Welcome: the host's own (each player keeps its own)
    uint8_t predictionWindow = 8;
    // Welcome, Loaded, SessionState (the current or last match), Inputs, InputsAck, Records
    uint64_t matchId = 0;
    // Loaded
    uint32_t stateChecksum = 0;
    uint32_t first = 0;
    // Inputs: frames first .. first + frames.size() - 1; InputsAck: `first`
    // is the next frame wanted
    std::vector<FrameRecord> frames;
    // InputsAck: the spectator's next frame to play, and whether its battle
    // has reached the result (the keeper's relay says Bye once a viewer is
    // there on the set's last game; `first` only says what it has in hand).
    // After `first`: builds before the relay stop reading there (playedTo 0).
    uint32_t playedTo = 0;
    bool decided = false;
    // Bye: why the sender ends the session, worded for the other side; empty
    // when it just left
    std::string text;
    // Matches: a slice of the host's kept matches, oldest first (at most
    // kMatchesPerMessage), from list index sliceAt of sliceOf in all. Builds
    // before M5 sent the whole list (sliceAt 0, sliceOf its size).
    std::vector<MatchEntry> matches;
    uint8_t sliceAt = 0, sliceOf = 0;
    // Records: slice `part` of `parts` of player `recordsOf`'s set for match
    // `matchId`, whose CRC is `recordsCrc`
    std::vector<uint8_t> data;
    uint16_t part = 0, parts = 0;
    uint32_t recordsCrc = 0;
    uint8_t recordsOf = 0;
    // Reject
    RejectReason reason = RejectReason::WrongCode;
};

std::vector<uint8_t> Encode(const Message& m);
std::optional<Message> Decode(const uint8_t* data, size_t len);

} // namespace sfv::lobby
