#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cmath>
#include <vector>
#include <utility>
#include <string>
#include <string_view>
#include <algorithm>
#include "map_effect.hpp"

enum class Side : uint8_t { Neutral = 0, Blue = 1, Red = 2 };

// Match explicit launcher arguments; invalid side text must not default BLUE.
inline bool parse_player_side(std::string_view name, Side& side) {
    if (name == "blue" || name == "BLUE") side = Side::Blue;
    else if (name == "red" || name == "RED") side = Side::Red;
    else if (name == "neutral" || name == "NEUTRAL") side = Side::Neutral;
    else return false;
    return true;
}
inline const char* player_side_name(Side side) {
    switch (side) {
        case Side::Blue: return "BLUE";
        case Side::Red: return "RED";
        case Side::Neutral: return "NEUTRAL";
    }
    return "INVALID";
}

// Player/side-owned assessment of a detected contact. This is deliberately
// separate from authoritative Entity.side: UNKNOWN must never be encoded as
// world-truth NEUTRAL.
enum class ContactAffiliation : uint8_t {
    Unknown = 0,
    Friendly = 1,
    Neutral = 2,
    Hostile = 3
};
// Side-owned game assessment, independent of displayed contact solution.
enum class FireControlQuality : uint8_t { None = 0, BearingOnly = 1, Positional = 2, FireControl = 3 };
enum class ContactSolution : uint8_t {
    Exact = 0,       // Friendly/authoritative own-side track
    BearingOnly = 1, // Single ESM line of bearing; range unknown
    PassiveFix = 2,  // Multi-receiver passive positional estimate
    RadarTrack = 3,  // Active-radar positional track
    ActiveSonarEcho = 4 // Active sonar echo with measured bearing and range
};
// Preserve the existing Active / Passive / Intermittent numeric values.
enum class EmconMode : uint8_t { Active = 0, Passive = 1, Intermittent = 2 };

// A normal order must not change the ship-level EMCON mode.
// Follow, only at a point of a route, is what the mission or side says (GR-044).
enum class EmconModeOrder : uint8_t { Preserve = 0, Active = 1, Passive = 2, Intermittent = 3, Follow = 4 };
constexpr EmconModeOrder emcon_order_for_mode(EmconMode mode) {
    return static_cast<EmconModeOrder>(static_cast<uint8_t>(mode) + 1);
}
enum class SensorFamily : uint8_t { None = 0, Radar = 1, Sonar = 2, ESM = 3, Jammer = 4 };
constexpr uint8_t MAX_TRACK_SENSORS = 32;


inline const char* emcon_mode_name(EmconMode mode) {
    switch (mode) {
        case EmconMode::Active: return "Active";
        case EmconMode::Passive: return "Passive";
        case EmconMode::Intermittent: return "Intermittent";
    }
    return "Unknown";
}

constexpr uint16_t NETWORK_PROTOCOL_VERSION = 112;
inline constexpr size_t MAX_FOLLOWED = 4; // GR-045.
// GR-098. Join: into the group of the unit group_with; the unit itself begins a new one. Split ends the whole group.
// Name: calls the unit's group by name; without one, the server suggests another.
enum class GroupOrder : uint8_t { None = 0, Join = 1, Leave = 2, Split = 3, Name = 4 };
inline constexpr uint8_t MAX_GROUPS = 99;

enum class PacketType : uint8_t {
    JoinSide = 1,
    CommandOrder = 2,
    WorldSnapshot = 3,
    JoinResult = 5,
    DebugViewRequest = 6,
    DebugTruthSnapshot = 7,
    TimeRate = 9,
    Route = 10,
    GameInfo = 11,        // Text packet, after joining and whenever another scenario starts.
    ScenarioRequest = 12, // Only from the computer the server runs on.
    ScenarioList = 13,    // Text packet answering it.
    Strategy = 14,
    TurnReady = 15,
    MessagesRead = 16,
    PlayerName = 18,  // Before joining, or to change it.
    PlayerList = 19,  // Text packet: who is in the game. For everybody.
    OrderList = 17, // Text packet: the side's orders that are new or have changed.
    MapEffects = 20,  // GR-073: what a side sees happen. Unreliable.
    PackedPicture = 21, // GR-101: a picture made smaller (picture_packing.hpp).
    Chat = 22,        // GR-101, as the rest of these.
    Lobby = 23,       // Ready, start, pause, remove.
    UnitRequest = 24, // Who commands which unit.
    UnitCommand = 25, // Text packet: the same for all of a side.
    GameOver = 26,    // GR-112. Text packet: who has won. For everybody.
    ServerVersion = 8, // Sent before JoinResult. Older clients ignore it.
    SideEvent = 4 // Reliable, ordered side-scoped event stream on ENet channel 1
};

enum class DoctrinePosture : uint8_t {
    Hold = 0,  // Nothing by itself: no missiles, point defense, chaff or jammer
    Tight = 1, // Against missiles that come at the unit
    Free = 2   // Against every missile, and chaff earlier
};

enum class WeaponControlStatus : uint8_t {
    Hold = 0,   // Manual weapons release only
    Tight = 1,  // Auto-fire only on contacts known to be hostile
    Free = 2    // Auto-fire on anything not marked friendly or neutral
};

#pragma pack(push, 1)
// The typical target a range ring is measured against (GR-023).
enum class RangeBasis : uint8_t { None = 0, Ship = 1, Aircraft = 2, Submarine = 3 };
struct SensorState { uint32_t sensor_id = 0; SensorFamily family = SensorFamily::None; EmconMode mode = EmconMode::Passive; uint8_t emitting = 0; uint8_t controllable = 0; char name[48]{}; float range_nm = 0.0f; uint8_t range_requires_emission = 0; RangeBasis range_basis = RangeBasis::None; uint8_t range_left = 100; /* GR-123: per cent, when jammed. */ float nominal_range_nm = 0.0f; /* Catalogue range; truth view only. */ };

inline constexpr int JAMMER_ROW_ID = 0x7FFFFFFE; // GR-085: a ship has one jammer; it stands for no sensor record.

enum class EmconDisplayMode : uint8_t { Active = 0, Passive = 1, Intermittent = 2, Mixed = 3, Unavailable = 4 };

// Summarize only sensors governed by ship-level EMCON. ESM and passive-only
// sonar are receivers and do not make an otherwise uniform ship state Mixed.
inline EmconDisplayMode summarize_ship_emcon(const SensorState* sensors, size_t count) {
    bool found = false;
    EmconMode first = EmconMode::Passive;
    for (size_t i = 0; i < count; ++i) {
        const auto& sensor = sensors[i];
        const bool applicable = sensor.family == SensorFamily::Radar ||
            (sensor.family == SensorFamily::Sonar && sensor.controllable);
        if (!applicable) continue;
        if (!found) { first = sensor.mode; found = true; }
        else if (sensor.mode != first) return EmconDisplayMode::Mixed;
    }
    return found ? static_cast<EmconDisplayMode>(first) : EmconDisplayMode::Unavailable;
}

// GR-029. The order here is the order in game_doctrine::fields().
enum class DoctrineField : uint8_t {
    WeaponsAir, WeaponsSurface, WeaponsSubsurface, SelfDefense, AutoChaff, AutoPointDefense, RadarWhenAttacked,
    ReturnFire, Evade, ChaffReserve, AutoGuns, UncertainTargets, MissileReserve, RoundsMissile, RoundsAir, RoundsSurface,
    RoundsSubsurface, RangeAir, RangeSurface, RangeSubsurface, Radar, Sonar, Radio, RadioInterval, UrgentReports, WithdrawBelow, Aggressiveness, AnswerCalls, AskContacts, Transponder, HideAmongMerchants, AttackBases, Count
};
inline constexpr size_t DOCTRINE_FIELDS = static_cast<size_t>(DoctrineField::Count);
static_assert(DOCTRINE_FIELDS <= 32, "One bit for each: a further rule needs wider masks wherever doctrine_bit is used.");
constexpr uint32_t doctrine_bit(DoctrineField field) { return 1u << static_cast<unsigned>(field); }

struct Doctrine {
    // Weapons start on Hold so that opening fire stays deliberate.
    uint8_t value[DOCTRINE_FIELDS]{0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 2, 2, 2, 2, 85, 85, 85, 1, 1, 2, 3, 1, 40, 0, 0, 1, 1, 0, 0};
    bool operator==(const Doctrine&) const = default;
    uint8_t& operator[](DoctrineField field) { return value[static_cast<size_t>(field)]; }
    uint8_t operator[](DoctrineField field) const { return value[static_cast<size_t>(field)]; }
    DoctrinePosture self_defense() const { return static_cast<DoctrinePosture>((*this)[DoctrineField::SelfDefense]); }
    void set_self_defense(DoctrinePosture posture) { (*this)[DoctrineField::SelfDefense] = static_cast<uint8_t>(posture); }
    void set_weapon_control(WeaponControlStatus status) {
        for (const auto field : {DoctrineField::WeaponsAir, DoctrineField::WeaponsSurface, DoctrineField::WeaponsSubsurface})
            (*this)[field] = static_cast<uint8_t>(status);
    }
};

// GR-038. A doctrine as data. The game knows only these values, never a doctrine by
// its name, so that players can define their own. Orders carry the whole definition:
// server and clients need not have the same files.
enum class DoctrineShape : uint8_t { Anywhere = 0, Circle = 1, Route = 2, Line = 3, Count };
enum class LookFirst : uint8_t { Warships = 0, Merchants = 1, Nearest = 2, Nobody = 3, Count };
enum class EnemyAction : uint8_t { Attack = 0, Shadow = 1, Ignore = 2, Count };
enum class TargetChoice : uint8_t { Any = 0, Ships = 1, Submarines = 2, Aircraft = 3, Count };
struct DoctrineStyle {
    char key[24]{'n', 'o', 'n', 'e'}; // Scenario name.
    char name[40]{'N', 'o', ' ', 's', 'p', 'e', 'c', 'i', 'a', 'l', ' ', 'o', 'r', 'd', 'e', 'r', 's'};
    DoctrineShape shape = DoctrineShape::Anywhere;
    LookFirst look_first = LookFirst::Warships;
    EnemyAction enemy = EnemyAction::Attack;
    TargetChoice targets = TargetChoice::Any; // Whom it looks for and goes after. Not whom it may fire at.
    uint8_t look_on_hold = 1;   // Looks at contacts even when it may attack nobody: looking is not firing.
    uint8_t travel_first = 0;   // Goes straight there before doing anything else.
    uint8_t supply_ships = 0;   // Unarmed ships take part instead of keeping their course.
    float patrol_kts = 0.0f, submarine_kts = 0.0f; // Zero: as the ship was going.
    float inspect_nm = 5.0f;    // How close it goes to see what a contact is.
    float keep_nm = 0.0f;       // Distance kept from an enemy. Zero: as its weapons suggest.
    float arc_deg = 50.0f;      // How far a line reaches to each side.
    bool operator==(const DoctrineStyle&) const = default;
};
// What units have been told to do, and where, in degrees.
struct Strategy {
    DoctrineStyle style;
    float lon = 0.0f, lat = 0.0f;       // Center, or start of a route.
    float to_lon = 0.0f, to_lat = 0.0f; // End of a route, or middle of a line.
    float radius_nm = 15.0f;
    float pursuit_nm = 10.0f;             // How far outside the area a contact is still followed.
    Doctrine rules;         // GR-044: rules of engagement for the units with these orders.
    uint32_t rules_set = 0; // Those of them that count; the rest follow the side.
    bool operator==(const Strategy&) const = default;
};
// GR-044. Several missions can run at once. Units without one carry out their side's
// own doctrine, which counts as mission 0.
inline constexpr size_t MAX_MISSIONS = 16;
struct Mission {
    uint8_t id = 0; // From 1.
    char name[40]{};
    Strategy orders;
};
enum class MissionOrder : uint8_t { Set = 0, Delete = 1, Assign = 2 };
inline constexpr uint8_t NEW_MISSION = 255;
struct StrategyPacket {
    PacketType type = PacketType::Strategy;
    MissionOrder order = MissionOrder::Set;
    uint8_t mission = 0;   // NEW_MISSION with Set adds one.
    uint32_t unit = 0;     // Assign only.
    char name[40]{};       // Set only, and not for mission 0.
    Strategy strategy;     // Set only.
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

enum class ScenarioAction : uint8_t { List = 0, Load = 1 };
struct ScenarioRequestPacket {
    PacketType type = PacketType::ScenarioRequest;
    ScenarioAction action = ScenarioAction::List;
    char file[160]{}; // As named in the list.
    char styles[2][24]{}; // GR-104: how BLUE and RED play. Empty: as the scenario says.
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

// For Mission, controlled_id is the mission's number.
enum class DoctrineScope : uint8_t { None = 0, Unit = 1, Side = 2, Mission = 3 };

struct JoinPacket {
    PacketType type = PacketType::JoinSide;
    Side side;
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

// GR-067. UTF-8; the server tidies it up and may add a number.
struct PlayerNamePacket {
    PacketType type = PacketType::PlayerName;
    char name[64]{};
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

struct ChatPacket {
    PacketType type = PacketType::Chat;
    uint8_t to_all = 0; // Otherwise to the sender's side.
    char text[288]{};
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

// Start and Remove are for the host. Pause and Resume are for everybody.
enum class LobbyAction : uint8_t { Ready = 1, NotReady = 2, Start = 3, Pause = 4, Resume = 5, Remove = 6 };
struct LobbyPacket {
    PacketType type = PacketType::Lobby;
    LobbyAction action = LobbyAction::Ready;
    char name[64]{}; // Whom to remove.
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};
inline constexpr uint32_t REMOVED_BY_HOST = 1; // Goes with the disconnection: do not come back by itself.

enum class UnitAction : uint8_t { Ask = 1, Release = 2, Give = 3, Yes = 4, No = 5 };
struct UnitRequestPacket {
    PacketType type = PacketType::UnitRequest;
    UnitAction action = UnitAction::Ask;
    uint32_t id = 0; // The unit; for Yes and No the question.
    char to[64]{};   // For Give.
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

enum class JoinResultCode : uint8_t { Accepted, InvalidSide, ProtocolMismatch, AlreadyJoined, Full };
struct JoinResultPacket {
    PacketType type = PacketType::JoinResult;
    JoinResultCode result = JoinResultCode::InvalidSide;
    Side side = Side::Neutral;
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
    uint8_t debug_view_available = 0;
};

// Tells the client what the server is, also when the join is refused. For display
// only: whether they can play together is decided by protocol_version.
struct ServerVersionPacket {
    PacketType type = PacketType::ServerVersion;
    char number[16]{};
    char build[16]{};
};

struct DebugViewRequestPacket {
    PacketType type = PacketType::DebugViewRequest;
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
    uint8_t enabled = 0;
};

// GR-034. The speed of time this side asks for: 1, 2, 5, 10 or 30.
struct TimeRatePacket {
    PacketType type = PacketType::TimeRate;
    uint8_t rate = 1;
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

// GR-065. In a game played in turns: this side has finished planning, or has not after all.
enum class TurnPhase : uint8_t { Live = 0, Planning = 1, Running = 2 };
struct TurnReadyPacket {
    PacketType type = PacketType::TurnReady;
    uint8_t ready = 1;
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

// GR-065. The player has seen the messages up to this number.
struct MessagesReadPacket {
    PacketType type = PacketType::MessagesRead;
    uint64_t sequence = 0;
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

// GR-034. What a unit does when it reaches a point of its route. Everything not
// ordered stays as it is.
struct RouteOrders {
    uint8_t set_speed = 0;
    uint8_t set_elevation = 0;
    float speed_kts = 0.0f;
    float elevation_m = 0.0f; // Above (+) or below (-) mean sea level.
    EmconModeOrder radar = EmconModeOrder::Preserve;
    EmconModeOrder sonar = EmconModeOrder::Preserve;
    uint16_t hold_min = 0;    // Stays at the point this long, circling it if it has way on.
    // GR-044. Rules of engagement that become the unit's own, and those it takes from
    // its mission or side again. Radar and sonar have their orders above.
    uint32_t rules_set = 0, rules_follow = 0;
    Doctrine rules;
};

// Points a unit steers for, one after another. No points cancels the route.
inline constexpr size_t MAX_ROUTE_POINTS = 16;
struct RoutePacket {
    PacketType type = PacketType::Route;
    uint32_t controlled_id = 0;
    uint8_t append = 0; // 1 adds to the present route.
    uint8_t loop = 0;   // 1 starts again after the last point. Not for append.
    // 1 when this is the present route with changes. Points reached since then, by
    // TrackState::route_passed, are left out so that the unit does not turn back.
    uint8_t edit = 0;
    uint8_t based_on = 0;
    uint8_t count = 0;
    float lon[MAX_ROUTE_POINTS]{};
    float lat[MAX_ROUTE_POINTS]{};
    RouteOrders orders[MAX_ROUTE_POINTS]{};
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

inline bool debug_view_request_allowed(const DebugViewRequestPacket& request, bool server_enabled, bool joined) {
    return server_enabled && joined && request.type == PacketType::DebugViewRequest &&
           request.protocol_version == NETWORK_PROTOCOL_VERSION && request.enabled <= 1;
}

inline JoinResultCode evaluate_join(const JoinPacket& request, bool joined) {
    if (request.protocol_version != NETWORK_PROTOCOL_VERSION) return JoinResultCode::ProtocolMismatch;
    if (joined) return JoinResultCode::AlreadyJoined;
    if (request.side != Side::Blue && request.side != Side::Red && request.side != Side::Neutral)
        return JoinResultCode::InvalidSide;
    return JoinResultCode::Accepted;
}

// GR-047. How a weapon gets to its target. Without points it goes straight there.
inline constexpr size_t MAX_WEAPON_POINTS = 15;
static_assert(MAX_WEAPON_POINTS < MAX_ROUTE_POINTS, "A path and its target are shown as one route.");
inline constexpr uint8_t SEEKER_AUTOMATIC = 0, SEEKER_AT_DISTANCE = 255; // In between: at that waypoint, from 1.
enum class SearchLayer : uint8_t { Automatic = 0, Above = 1, Below = 2 }; // GR-087.
// GR-117. What a weapon for land is aimed at.
enum class BasePart : uint8_t { Automatic = 0, Runway = 1, Shelters = 2, Buildings = 3, Defences = 4, Radar = 5, Count };
struct WeaponPath {
    uint8_t count = 0;
    uint8_t seeker_at = SEEKER_AUTOMATIC; // When it starts to search.
    uint8_t popup = 0;                    // GR-051: climbs and dives at the end. Goes with or without points.
    SearchLayer search_layer = SearchLayer::Automatic; // Torpedoes. Goes with or without points, and by itself to one on its wire.
    BasePart aim_part = BasePart::Automatic; // GR-117. Goes with or without points.
    float seeker_nm = 0.0f;               // Way left to the target then, for SEEKER_AT_DISTANCE.
    float lon[MAX_WEAPON_POINTS]{};
    float lat[MAX_WEAPON_POINTS]{};
};

// What keeps a loaded weapon from its full range at the moment (GR-023).
enum class WeaponLimit : uint8_t { None = 0, FireControlRadar = 1, HeightRadar = 2, TooDeep = 3, Submerged = 4, TooHigh = 5, Damaged = 6, TooFast = 7, LaunchSpeed = 8 };
struct WeaponState {
    uint8_t weapon_id;       // Stable per-platform inventory index
    uint8_t weapon_type;     // 1 = missile, 2 = gun, 3 = inventory-only, 4 = torpedo, 5 = defensive store, 6 = gun of an aircraft: fired by the crew itself, and at ships and bases when bomb is set
    uint32_t ammo;           // Rounds left. Like max_ammo below, the real number: neither is capped.
    uint8_t ready;
    uint32_t max_ammo;
    uint8_t cooldown_sec;
    float range_nm;
    float speed_kts;
    int16_t damage_dp;
    char name[32];
    float reach_nm = 0.0f;           // Current reach; zero when it cannot be fired.
    WeaponLimit limit = WeaponLimit::None;
    uint8_t bearing_only_launch = 0; // 1 when the weapon may be fired down a line of bearing
    uint8_t path_points = 0;         // GR-047: waypoints it can be given; 0 when it only goes straight.
    float fast_speed_kts = 0.0f, fast_range_nm = 0.0f; // GR-040: torpedoes with several speeds; range_nm is the slow setting.
    float medium_speed_kts = 0.0f, medium_range_nm = 0.0f; // Zero with two speeds.
    uint16_t arc = 0x0FFF;           // GR-036: 30-degree sectors it can fire into now, clockwise from the bow.
    uint8_t popup = 0;               // 1 can climb and dive at the end, 2 always does.
    float surface_range_nm = 0.0f;   // GR-054: listed range against ships; range_nm unless the weapon is a guided SAM.
    float air_run_nm = 0.0f;         // GR-054: how far it flies at an aircraft if fired now; 0 when it cannot be.
    uint8_t spread = 0;              // GR-072: torpedoes in one launch of an unguided torpedo; 0 for every other weapon.
    uint8_t spreads_ready = 0;       // Mounts that are loaded now.
    uint8_t in_tubes = 0;            // GR-114: it leaves through a torpedo tube.
    uint8_t tubes_loaded = 0;        // Tubes that hold it.
    float tube_ready_sec = 0.0f;     // Until the next one is in; zero when none is being loaded.
    uint8_t bomb = 0;                // GR-118: the aircraft flies to the target to drop it, from any distance. For weapon_type 1 a strikes::BombKind.
    uint8_t land = 0;                // GR-125: whether it can be fired at a base, by order. Bits below.
};

inline constexpr uint8_t LAND_CAN = 1, LAND_ONLY = 2, LAND_NUCLEAR = 4; // WeaponState::land.
constexpr uint8_t STRAFING_WEAPON_ID = 254; // GR-122: the gun that the pilot aims, ordered at a ship or base.
constexpr uint8_t MAX_TRACK_WEAPONS = 64;

// GR-114. By WeaponState.weapon_id, 255 for none.
struct TubeState { uint8_t loaded = 255, next = 255, changing = 0; float ready_sec = 0.0f; /* Zero: next waits for the crew. */ uint64_t fits = 0; /* One bit for each weapon_id. */ };
constexpr uint8_t MAX_TUBES = 10;

enum class MastOrder : uint8_t { Preserve = 0, Lower = 1, Raise = 2 };
enum class SwitchOrder : uint8_t { Preserve = 0, Off = 1, On = 2 };
// GR-033. How an order to turn or change speed is carried out. It stays in effect
// until another one is given; a crash stop ends when the ship has stopped.
enum class HelmMode : uint8_t { Preserve = 0, Standard = 1, Hard = 2, Evasive = 3, CrashStop = 4 };

// GR-040. Automatic: fast when the target is well within that range.
enum class TorpedoSpeed : uint8_t { Automatic = 0, Slow = 1, Fast = 2, Medium = 3 };

// GR-050: orders about an aircraft. Return may name another base; the rest are for aircraft aboard.
// GR-092: Patrol takes turns with others at the place around follow[0] that follow_nm, station and station_deg
// name, or with follow_count 0 ends that. For aircraft aboard and in the air.
enum class AirOrder : uint8_t { None = 0, Prepare = 1, Launch = 2, StandDown = 3, Return = 4, Refuel = 5, Patrol = 6 };

// GR-089. Where a unit that follows others keeps itself: on whatever side it is, or in a place
// on a bearing from them, measured from their course (Relative) or from north (True).
enum class Station : uint8_t { AnySide = 0, Relative = 1, True = 2 };

enum class BuoyKind : uint8_t { None = 0, Passive = 1, Active = 2 }; // GR-110.
struct CommandPacket {
    PacketType type = PacketType::CommandOrder;
    uint32_t controlled_id;     // Friendly platform receiving this command
    float target_heading_deg;
    float target_speed_kts;     // Negative is astern, for surface ships
    uint64_t target_contact_handle; // Opaque side-scoped handle; zero means no target
    EmconModeOrder emcon_order = EmconModeOrder::Preserve;
    SensorFamily sensor_family = SensorFamily::None;
    uint8_t set_sensor_emcon = 0;
    uint32_t sensor_id = 0;
    EmconMode sensor_emcon = EmconMode::Passive;
    uint8_t fire_missile;     // Generic manual weapon release (legacy field name)
    uint8_t weapon_slot;      // WeaponState.weapon_id for the firing platform
    uint8_t deploy_chaff;
    uint8_t fire_gun;         // Legacy compatibility field
    uint8_t set_contact_affiliation; // 1 when affiliation below is an operator override
    ContactAffiliation contact_affiliation = ContactAffiliation::Unknown;
    // GR-029. Only the settings named in doctrine_set change; those in
    // doctrine_reset follow the next level again (GR-044). Such an order does nothing else.
    DoctrineScope doctrine_scope = DoctrineScope::None;
    uint32_t doctrine_set = 0, doctrine_reset = 0;
    Doctrine doctrine;
    // GR-018. Elevation is metres above (+) or below (-) mean sea level.
    uint8_t set_elevation = 0;
    float target_elevation_m = 0.0f;
    MastOrder mast_order = MastOrder::Preserve;
    MastOrder wire_order = MastOrder::Preserve; // GR-082. Raise: stream it.
    HelmMode helm = HelmMode::Preserve;
    // A unit on a route ignores the course above unless this is 1, which ends the route.
    uint8_t new_course = 0;
    uint8_t emergency_blow = 0; // GR-035: submarines only. Cannot be stopped before the surface.
    uint8_t crash_dive = 0;     // GR-037: surfaced submarines built for it.
    MastOrder snorkel_order = MastOrder::Preserve;
    TorpedoSpeed torpedo_speed = TorpedoSpeed::Automatic; // For a launch, or for the torpedo below.
    WeaponPath path;         // GR-047: for a launch, or with set_path for the torpedo below.
    uint8_t set_path = 0;
    uint32_t torpedo_id = 0; // GR-040: own torpedo on its wire. Such an order does nothing else.
    SwitchOrder link_jammer_order = SwitchOrder::Preserve; // GR-043.
    SwitchOrder jam_radars = SwitchOrder::Preserve, lay_chaff = SwitchOrder::Preserve; // GR-123. Such an order does nothing else.
    SwitchOrder press_on_order = SwitchOrder::Preserve; // GR-033: faster than the sea allows, at the risk of damage.
    uint8_t call_up = 0; // GR-043: signal a submerged vehicle to come up and report. Such an order does nothing else.
    uint8_t ask_identity = 0; // GR-102: ask target_contact_handle by radio who it is. Such an order does nothing else.
    // GR-113. 1: lay mine_type (a catalogue number) from one place to the other. 2: stop. Such an order does nothing else.
    uint8_t lay_mines = 0; // 3: go on with the work the scenario has given (GR-129).
    uint32_t mine_type = 0;
    uint16_t mine_spacing_yd = 0;
    float mine_from_lon = 0.0f, mine_from_lat = 0.0f, mine_to_lon = 0.0f, mine_to_lat = 0.0f;
    // GR-127, with the places above. mark_mines: 1 a mined area, 2 a safe lane, mine_spacing_yd wide; 3 takes mine_mark_id away.
    // GR-129: 4 and 5 switch the controlled field mine_mark_id on and off.
    // It is the whole side's. sweep_mines: 1 sweep or hunt along the line, 2 stop. Such an order does nothing else.
    uint8_t mark_mines = 0, sweep_mines = 0, sweep_gear = 0, sweep_passes = 1;
    uint32_t mine_mark_id = 0;
    BuoyKind drop_buoy = BuoyKind::None; // GR-110: here and now. Such an order does nothing else.
    uint8_t ram = 0; // GR-039: steer to hit target_contact_handle. A new course or route ends it.
    // GR-045. Keep a distance from these own units (Entity.id) or contacts (handle);
    // none stops following. Such an order does nothing else.
    uint8_t set_follow = 0, follow_count = 0;
    float follow_nm = 0.0f;
    uint64_t follow[MAX_FOLLOWED]{};
    Station station = Station::AnySide; // GR-089. With set_follow.
    float station_deg = 0.0f;           // From 0 to below 360.
    SwitchOrder computer_order = SwitchOrder::Preserve; // Hand this unit to the computer, or take it back.
    SwitchOrder fire_hold = SwitchOrder::Preserve; // The computer's own: no automatic fire at ships for now.
    uint8_t evading_missile = 0; // The computer's own: this aircraft is throwing off a missile (GR-048), or this ship runs for its life (GR-089).
    AirOrder air_order = AirOrder::None; // GR-050. Such an order does nothing else.
    uint32_t base_id = 0;                // Return and Refuel: where to; zero for the nearest.
    GroupOrder group_order = GroupOrder::None; // GR-098.
    uint32_t group_with = 0;
    char name[24]{};             // For GroupOrder::Name and set_callsign.
    uint8_t change_tube = 0;     // GR-114. The number of a torpedo tube, from 1, which gets weapon_slot. Such an order does nothing else.
    uint8_t set_callsign = 0;    // GR-111. To name, which may hold [num]; empty: as the rules say.
    uint8_t patrol_count = 0;            // Patrol: aircraft kept up at a time.
    uint8_t accept_risk = 0;             // Launch: in a sea that is too high for it.
    uint8_t by_computer = 0; // Steering it by hand takes a unit back; the computer's own orders do not.
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

inline constexpr uint8_t MAX_PATROL_COUNT = 4;
// GR-092: where an aircraft takes its turn on patrol. No guide: nowhere.
struct PatrolState {
    uint32_t guide = 0;
    float nm = 0.0f, deg = 0.0f;
    Station station = Station::Relative;
    uint8_t count = 0;
};

enum class PlatformDomain : uint8_t { Unknown = 0, Surface = 1, Air = 2, Subsurface = 3, Land = 4 };

// Reserved weapon-entity classification for the unified inventory model.
// Not yet connected to Entity or simulation behavior.
enum class WeaponKind : uint8_t { None = 0, Missile = 1, Torpedo = 2 };

enum class InboundThreat : uint8_t {
    None = 0,
    Inbound = 1,       // On course for an own unit.
    InWeaponRange = 2  // A missile inside an own unit's air-defense range; course unknown or elsewhere.
};

// GR-082. Silent: hears everything, says nothing. CutOff: neither. Wire: hears by its wire antenna, cannot send.
enum class RadioState : uint8_t { Reports = 0, Silent = 1, CutOff = 2, Wire = 3, Jammed = 4 };
// Control: a drone or guided weapon and the unit that controls it. Broken: it was one. Net: two units in contact.
enum class LinkLine : uint8_t { None = 0, Control = 1, Broken = 2, Net = 3 };

enum class SeekerState : uint8_t { Silent = 0, Searching = 1, Locked = 2 };

// GR-113. Mines of one type aboard an own unit.
inline constexpr size_t MAX_MINE_KINDS = 4;
struct MinesAboard { uint32_t type = 0; uint16_t count = 0, least_yd = 0, most_yd = 0; char name[24]{}; };

struct TrackState {
    uint64_t id; // Own units: Entity.id. Non-friendly contacts: opaque side-scoped handle.
    Side side; // Authoritative side is populated for own units only; do not infer contact affiliation from this.
    ContactAffiliation affiliation;
    uint8_t is_missile;
    uint8_t is_submarine = 0; // Friendly platform type for ownship symbology only.
    uint8_t is_aircraft = 0;  // Friendly platform type for ownship symbology only.
    PlatformDomain platform_domain = PlatformDomain::Unknown; // Side-assessed domain classification; Unknown until classified.
    uint8_t radar_active;
    uint8_t classified;
    uint8_t platform_identified;
    uint8_t motion_known;
    ContactSolution solution;
    FireControlQuality fcs_quality = FireControlQuality::None; // Server-assessed game track quality.
    uint8_t lost = 0;  // GR-078: overdue, by the server's judgement; drawn dimmed whatever sensor held it.
    uint8_t aging = 0; // contact_aging::Kind.
    uint8_t unshared = 0; // GR-082: other units of the side have not been told of this contact.
    RadioState radio = RadioState::Reports; // Own units.
    char link_name[24]{};
    float report_every_sec = 0.0f, next_report_sec = 0.0f, last_heard_sec = -1.0f; // Every zero seconds: all the time. Never heard: -1.
    uint32_t linked_to = 0; // Another own unit.
    LinkLine link_line = LinkLine::None;
    // Contacts: which own unit saw it last, and how and how long ago the others were told. Link: game_comms::Link, or 6 by lamp.
    uint32_t seen_by = 0;
    uint8_t report_link = 0;
    float report_age_sec = 0.0f;
    uint8_t wire_streamed = 0;
    float wire_max_kts = 0.0f, wire_max_m = 0.0f, wire_ready_sec = 0.0f; // Zero knots: no wire antenna. Ready in: seconds.
    float solution_age_sec; // Age of side-owned selected observation; presentation only
    float bearing_deg;
    float uncertainty_major_nm;
    float uncertainty_minor_nm;
    float uncertainty_axis_deg = 0.0f; // GR-083: true bearing of the major axis.
    float settling_sec = 0.0f;         // How much longer it has to be tracked until its position is good.
    float bearing_origin_lon;
    float bearing_origin_lat;
    uint8_t esm_bearing_count;       // Persisted geometry for plotting/history
    uint8_t esm_live_bearing_count;  // Current valid observations (0, 1 or 2)
    // Side-owned receiver provenance for display-only line continuity.
    uint32_t esm_observer1_id = 0, esm_observer2_id = 0;
    int32_t esm_receiver1_id = 0, esm_receiver2_id = 0;
    float esm_bearing_error_deg = 0.0f, esm_bearing2_error_deg = 0.0f; // Half-widths.
    char emitter[32]{}; // Radar type named by ESM; empty when unknown.
    float esm_lob_max_range_nm;
    float esm_bearing2_deg;
    float esm_bearing2_origin_lon;
    float esm_bearing2_origin_lat;
    double lon; // Of the unit, or where a contact is thought to be. A float would be a few feet off in the east.
    double lat;
    float heading_deg;
    float speed_kts;
    // GR-033. Own units only: the orders being carried out and what is possible now.
    float ordered_heading_deg = 0.0f;
    float ordered_speed_kts = 0.0f; // Negative is astern.
    float speed_limit_kts = 0.0f;   // Damage and sea state included.
    float max_speed_kts = 0.0f;     // From the database: the most that can be ordered.
    uint8_t astern = 0;             // speed_kts is then the speed astern.
    uint8_t sea_limited = 0;
    float sea_limit_kts = 0.0f;     // What the sea alone allows.
    uint8_t press_on = 0;           // Ignores it.
    HelmMode helm = HelmMode::Standard;
    uint8_t route_count = 0;
    uint8_t follow_count = 0;    // GR-045. Own units only.
    uint8_t computer_commanded = 0;
    float follow_nm = 0.0f;
    uint64_t follow[MAX_FOLLOWED]{};
    Station station = Station::AnySide; // GR-089. Own units only.
    float station_deg = 0.0f;
    uint64_t ram_target = 0;     // GR-039: contact this unit is trying to ram. Own units only.
    float aground_min = 0.0f;    // GR-041: minutes until it floats free. Own units only.
    float underway_min = 0.0f;   // GR-042: minutes until the engines are ready, 0 before the order. Own units only.
    uint8_t engine_readiness = 0; // 0 ready, 1 cold iron, 2 in-port steaming.
    uint8_t unmanned_control = 0; // GR-043: 0 manned, 1 autonomous, 2 being taken over, 3 direct, 4 no link. Own units only.
    float take_over_min = 0.0f;
    uint8_t control_link = 0;      // 0 none, 1 line of sight, 2 satellite, 3 acoustic.
    uint8_t can_call_up = 0;       // 1 it would hear a signal to come up, 2 it is coming up.
    uint8_t link_jammed = 0;
    uint8_t navigation_lost = 0;   // Neither link nor satellite navigation.
    uint8_t link_jammer = 0;       // 0 not fitted, 1 off, 2 on.
    uint8_t radar_jammer = 0, chaff_lane = 0; // GR-123: the same. Own units only.
    float chaff_left_nm = 0.0f;
    uint8_t orders_waiting = 0; // GR-124: until it hears again. Own units only.
    uint8_t joined = 0;          // 1 held by a ship that struck it, 2 it struck and must back off.
    uint8_t routes_finished = 0; // Counts up when the last point is reached; wraps round.
    uint8_t route_loop = 0;
    uint8_t route_passed = 0;    // Counts up at every point; wraps round.
    float route_hold_min = 0.0f; // Left of the stay at the first point; zero when not there.
    float route_lon[MAX_ROUTE_POINTS]{};
    float route_lat[MAX_ROUTE_POINTS]{};
    RouteOrders route_orders[MAX_ROUTE_POINTS]{};
    // GR-049. Own aircraft with flight data only.
    uint8_t has_flight = 0;
    uint8_t throttle = 0;          // game_flight::Throttle.
    uint8_t fuel_state = 0;        // game_flight::Fuel: enough, joker, bingo, too little to get back.
    uint8_t drop_tanks = 0;
    float fuel_pct = 0.0f;         // Of what it can carry now.
    float fuel_nm = 0.0f;          // Miles at cruise speed.
    float endurance_min = 0.0f;    // At the present speed and height.
    float home_nm = -1.0f;         // To the base it would return to; negative without one.
    uint32_t home_id = 0;
    PatrolState patrol; // GR-092.
    uint32_t returning_to = 0;
    uint32_t refuel_from = 0;      // GR-055: the ship or tanker it takes fuel from, or is on its way to.
    float refuel_min = -1.0f;      // Minutes until it is full; negative while not connected.
    uint8_t can_refuel = 0;        // game_flight::Gear bits it can take fuel with.
    uint8_t gives_fuel = 0;        // GR-056: the gear a tanker has fitted.
    float fuel_to_give_kg = 0.0f;  // And still get home.
    float minimum_kts = 0.0f, cruise_kts = 0.0f, military_kts = 0.0f, afterburner_kts = 0.0f; // At this height.
    // GR-053.
    float ground_m = 0.0f;         // Highest ground under it; zero over the sea.
    float crash_risk_pct = 0.0f;   // For three minutes of flying as it does now.
    uint8_t low_flight = 0;        // game_low_flight::Where.
    uint8_t climbs_over_ground = 0; // Higher than ordered, for the ground here or ahead.
    // GR-050. Own ships and bases that take aircraft.
    uint8_t air_capacity = 0, air_aboard = 0, helicopter_spots = 0, is_base = 0;
    float runway_m = 0.0f;         // The longest piece without a cut (GR-117).
    uint8_t runway_cuts = 0;
    float runway_repair_sec = 0.0f; // Until the next cut is filled.
    // GR-057.
    uint8_t catapults = 0, arresting_gear = 0;
    uint8_t steers_for_flying = 0; // Off its ordered course for aircraft that leave or land.
    float deck_wind_kts = 0.0f;
    // Estimated time until a weapon in flight arrives; negative when unknown.
    float missile_estimated_impact_sec = -1.0f;
    // GR-015. Own weapons that have switched on a seeker of their own: how far to each side it looks, and
    // how far ahead: at a large ship for a radar, at a target it hears well for a torpedo.
    SeekerState seeker = SeekerState::Silent;
    float seeker_half_deg = 0.0f, seeker_nm = 0.0f;
    TorpedoSpeed torpedo_speed = TorpedoSpeed::Automatic; // Own torpedoes with several speeds: the setting in use.
    uint8_t torpedo_has_medium = 0;
    uint8_t missile_warning = 0; // Own aircraft: a radar guides a missile onto it, GR-048.
    float missile_warning_deg = 0.0f; // Where that radar is.
    uint8_t ping_warning = 0;         // Own submarine: an active sonobuoy near by, GR-110.
    float ping_bearing_deg = 0.0f;
    uint8_t wake_warning = 0;         // Own ship: torpedo tracks in sight, GR-074.
    float wake_bearing_deg = 0.0f, wake_track_deg = 0.0f; // Where they are, and which way they run.
    uint8_t known_torpedo = 0; // A contact this side takes for a torpedo, whatever its label says.
    uint8_t on_wire = 0;
    // What it was fired at (own weapons) or the own unit it threatens (contacts).
    uint64_t weapon_target_id = 0;
    InboundThreat inbound = InboundThreat::None; // Contacts only, from side knowledge.
    // GR-018. For a contact only elevation_known and elevation_m may be set, and
    // only from a 3D radar measurement; the remaining fields are for own units.
    uint8_t elevation_known = 0;
    uint8_t elevation_controllable = 0;
    uint8_t em_mast_deployed = 0;
    uint8_t cavitating = 0;
    // GR-037. Own diesel submarines only; -1 means not fitted or not told.
    int8_t battery_pct = -1;
    int8_t aip_pct = -1;
    uint8_t snorkel_deployed = 0;
    uint8_t diesels_running = 0;
    uint8_t can_crash_dive = 0;
    float battery_rate_pct_per_hour = 0.0f; // Positive while charging.
    float battery_hours = -1.0f;            // Until empty or full at this rate.
    float thermal_layer_m = 0.0f; // Layer depth known to own ships; zero means none.
    float elevation_m = 0.0f;
    float ordered_elevation_m = 0.0f;
    float vertical_rate_mps = 0.0f;
    float water_from_m = 0.0f, water_to_m = 0.0f; // GR-046: depth of the sea here. Zero when unknown.
    float min_elevation_m = 0.0f;
    float max_elevation_m = 0.0f;
    int16_t dp;
    int16_t max_dp;
    uint8_t chaff_count;
    uint8_t chaff_active;
    uint8_t gun_cooldown_sec;
    float gun_range_nm;
    uint32_t missile_ammo;
    uint32_t alt_missile_ammo;
    uint32_t gun_ammo;
    uint8_t salvo_cooldown_sec;
    float weapon_range_nm;
    float nominal_gun_range_nm;    // Catalogue ranges; truth view only.
    float nominal_weapon_range_nm;
    // Harpoon surface radar detection envelopes for this platform, ordered:
    // Large, Medium, Small, Very Small, Stealthy. Friendly tracks only.
    float surface_radar_range_nm[5];
    float active_sonar_range_nm;
    float esm_range_nm;
    EmconMode radar_emcon; // Ship-level EMCON mode; friendly units only
    uint8_t radar_damaged; // Friendly system status only
    // GR-027. Own units only.
    uint8_t fire_pct = 0, flood_pct = 0; // Percent of the original hull lost each 30 minutes.
    uint8_t steering = 0;                // 1 jammed, 2 disabled.
    uint8_t power_out = 0, bridge_out = 0, abandoned = 0;
    uint8_t sensors_lost = 0;
    uint8_t sensor_count = 0;
    SensorState sensors[MAX_TRACK_SENSORS]{};
    char weapon_name[32];
    char alt_weapon_name[32];
    uint8_t weapon_count;
    WeaponState weapons[MAX_TRACK_WEAPONS];
    Doctrine doctrine;          // In effect now. Own units only.
    uint32_t doctrine_own = 0;  // Settings made for this unit; the rest follow its mission, then its side.
    uint8_t mission = 0;        // Own units only.
    uint8_t has_buoys = 0, buoys_passive = 0, buoys_active = 0; // GR-110. Own aircraft.
    uint8_t mine_kinds = 0, laying_mines = 0; // GR-113. Own units.
    uint8_t mine_jobs = 0; // GR-129: work on mines still to do, from the scenario.
    MinesAboard mines[MAX_MINE_KINDS]{};
    uint8_t sweep_fit = 0, sweeps_both = 0, sweep_phase = 0, sweep_gear = 0, sweep_done = 0, sweep_passes = 0; // GR-127. Own units: game_minesweeping.hpp.
    float sweep_wait_sec = 0.0f;
    uint8_t group = 0;          // GR-098. Own units only; zero without one.
    char group_name[24]{};
    char label[32];
    char nationality[24]{}; // Own units, and contacts once identified. Empty when not given.
    char voyage_from[24]{}, voyage_to[24]{}; // GR-091. The same.
    char claim[96]{};         // GR-102: who it says it is, for contacts. Nobody has checked it.
    float claim_age_sec = 0.0f;
    uint8_t claim_military = 0; // It says that it is one.
    char callsign[24]{};      // Own units: on the radio, for everybody (GR-102).
    char tactical[24]{};      // Own units: on their own nets (GR-111).
    uint8_t tube_count = 0;
    TubeState tubes[MAX_TUBES]; // Own submarines (GR-114).
    uint8_t unit_type = 0;    // naming::UnitType. Own units.
    // GR-103. Contacts: what the transponder said, and nothing if none has been received. Own units: what they send now.
    char signal[96]{};
    float signal_age_sec = 0.0f;
    uint8_t signal_military = 0;
    uint8_t has_transponder = 0; // Own units. For contacts: one like it would have one, in this year.
    char symbol[13]{};      // GR-005: MIL-STD-2525 code as far as it is known; empty for the frame alone.
    char class_name[32]{};  // NATO name of the class or type. Own units, and contacts once identified.
    uint32_t catalog_id = 0; // GR-077: database record, for its picture. Sent like class_name; for a weapon (is_missile) only the side's own.
};

// Reliable message stream independent from the lossy, high-frequency world
// snapshots. Sequence numbers are scoped to the receiving side.
struct SideEventPacket {
    PacketType type = PacketType::SideEvent;
    uint64_t sequence = 0;
    char text[384]{};
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};

// GR-079. A ship, submarine or base that the viewer's side knows to be destroyed.
inline constexpr size_t MAX_SUNK_MARKERS = 512;
#pragma pack(push, 1)
struct SunkMarker {
    uint64_t id = 0; // What its track had.
    double time_sec = 0.0;
    float lon = 0.0f, lat = 0.0f;
    ContactAffiliation affiliation = ContactAffiliation::Unknown;
    PlatformDomain domain = PlatformDomain::Surface;
    char label[32]{}, symbol[13]{}; // As far as the side knew it.
};
#pragma pack(pop)

// GR-110. A sonobuoy of the viewer's own side.
inline constexpr size_t MAX_BUOY_MARKS = 512;
#pragma pack(push, 1)
struct BuoyMark {
    float lon = 0.0f, lat = 0.0f;
    BuoyKind kind = BuoyKind::Passive;
    uint8_t received = 0;      // An aircraft receives it.
    uint8_t contact = 0;       // It has heard something in the last minute.
    float minutes_left = 0.0f;
};
#pragma pack(pop)

// GR-113. A minefield of the viewer's own side: a box of this depth around the line between two places.
// GR-127: also an area where it thinks there are mines, and each part of a lane that is swept or safe.
enum class MineMarkKind : uint8_t { Field = 0, Danger = 1, Lane = 2 };
inline constexpr size_t MAX_MINE_MARKS = 256, MAX_SIDE_MINE_MARKS = 200;
#pragma pack(push, 1)
struct MineMark {
    float from_lon = 0.0f, from_lat = 0.0f, to_lon = 0.0f, to_lat = 0.0f;
    float depth_nm = 0.0f;
    uint16_t laid = 0, left = 0;
    uint8_t lines = 1;
    uint8_t armed = 0; // All of them.
    char name[24]{};
    MineMarkKind kind = MineMarkKind::Field;
    uint8_t open = 0, passes = 0, begins = 0; // A lane: safe; how often it was swept; its first part.
    uint8_t controlled = 0, on = 1; // GR-129: a field that is switched from the shore.
    uint32_t id = 0;
};
#pragma pack(pop)
static_assert(std::is_trivially_copyable_v<MineMark>);

// GR-050. One of the viewer's own aircraft on deck or on the ground.
inline constexpr size_t MAX_AIRCRAFT_ABOARD = 512;
struct AircraftAboard {
    uint32_t id = 0, host_id = 0;
    char name[32]{}, class_name[32]{};
    char tactical[24]{}, nationality[24]{};
    uint8_t unit_type = 0;    // naming::UnitType.
    uint8_t status = 0;       // game_air_operations::Status.
    uint8_t armed = 0, launch_ordered = 0;
    uint8_t rotary = 0;
    uint8_t risk_pct = 0;     // Of a crash on leaving in this sea.
    uint8_t waits_for_wind = 0; // GR-057: too little wind over the deck yet.
    uint8_t host_ready = 0;   // Whether the ship or base can launch it now.
    float minutes = 0.0f;     // Until ready; while ready, until it stands down.
    // GR-086. Reach of its missiles against ships and against aircraft, zero without any, and how far out it can work.
    float strike_nm = 0.0f, intercept_nm = 0.0f, radius_nm = 0.0f;
    float land_nm = 0.0f;     // GR-125: reach of its missiles against bases, zero without any,
    uint8_t bombs = 0, guided_bombs = 0, light_bombs = 0; // and its bombs and rockets, how many of them are guided, and how many cut no runway.
    uint8_t radar = 0, jammer = 0; // GR-126: it finds others by itself; it jams radars (GR-123).
    uint8_t takes_fuel = 0, gives_fuel = 0; // GR-126: game_flight::Gear, in the air.
    PatrolState patrol; // GR-092.
    double minutes_to_launch() const { return status >= 4 ? 0.0 : minutes; } // game_air_operations::Status::Ready.
};

// Fixed header plus exactly track_count TrackState, mission_count Mission and
// aircraft_count AircraftAboard records.
struct SnapshotWireHeader {
    PacketType type = PacketType::WorldSnapshot;
    double sim_time_sec = 0;
    double map_center_lat = 0.0;
    double map_center_lon = 0.0;
    float wind_from_deg = -1.0f, wind_kts = 0.0f; // GR-057. Negative: calm.
    float scenario_depth_m = 0.0f; // GR-046: set by the scenario for the whole sea. Zero: see the depth map.
    uint16_t track_count = 0;
    uint32_t total_visible_tracks = 0;
    char recent_event[128]{};
    Doctrine side_doctrine; // The viewer's own side.
    Strategy side_strategy;
    uint8_t mission_count = 0; // Mission records after the tracks.
    uint16_t aircraft_count = 0; // AircraftAboard records after those.
    uint16_t sunk_count = 0;     // SunkMarker records after those.
    uint16_t buoy_count = 0;     // BuoyMark records after those.
    uint16_t mine_count = 0;     // MineMark records at the end.
    uint16_t game = 0; // Counts scenarios started by this server; matches GameInfo.
    uint8_t time_rate = 1, time_rate_wanted = 1; // GR-034: now, and asked for by the viewer's side.
    TurnPhase turn = TurnPhase::Live; // GR-065, and the rest of these.
    uint8_t turn_ready = 0;           // The viewer's side.
    uint8_t turn_waiting_for = 0;     // Sides that are not ready: 1 << Side.
    float turn_left_sec = -1.0f;      // Real time left to plan. Negative: no limit.
    double turn_end_sec = 0.0;        // Game time of the next pause.
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
};
#pragma pack(pop)

// GR-073. Fixed header plus exactly count MapEffect records.
#pragma pack(push, 1)
struct MapEffectsHeader {
    PacketType type = PacketType::MapEffects;
    uint16_t protocol_version = NETWORK_PROTOCOL_VERSION;
    uint16_t game = 0; // Matches GameInfo.
    uint8_t count = 0;
};
#pragma pack(pop)
inline std::vector<uint8_t> encode_effects(const MapEffect* effects, size_t count, uint16_t game) {
    MapEffectsHeader header;
    header.game = game;
    header.count = static_cast<uint8_t>(std::min(count, map_effect::PER_PACKET));
    std::vector<uint8_t> bytes(sizeof(header) + header.count * sizeof(MapEffect));
    std::memcpy(bytes.data(), &header, sizeof(header));
    if (header.count) std::memcpy(bytes.data() + sizeof(header), effects, header.count * sizeof(MapEffect));
    return bytes;
}
inline bool decode_effects(const uint8_t* data, size_t size, uint16_t game, std::vector<MapEffect>& effects) {
    MapEffectsHeader header;
    if (size < sizeof(header) || data[0] != static_cast<uint8_t>(PacketType::MapEffects)) return false;
    std::memcpy(&header, data, sizeof(header));
    if (header.protocol_version != NETWORK_PROTOCOL_VERSION || header.game != game || header.count > map_effect::PER_PACKET ||
        size != sizeof(header) + header.count * sizeof(MapEffect)) return false;
    effects.resize(header.count);
    if (header.count) std::memcpy(effects.data(), data + sizeof(header), header.count * sizeof(MapEffect));
    return std::all_of(effects.begin(), effects.end(), [](const MapEffect& e) {
        return std::isfinite(e.from_lon) && std::isfinite(e.from_lat) && std::isfinite(e.to_lon) && std::isfinite(e.to_lat); });
}

inline constexpr uint16_t MAX_SNAPSHOT_TRACKS = 512;
inline constexpr size_t MAX_CONNECTIONS = 32;
inline constexpr size_t MAX_NETWORK_EVENTS_PER_TICK = 128;
struct SnapshotPacket : SnapshotWireHeader {
    // A small default allocation preserves indexed construction by existing callers.
    std::vector<TrackState> tracks = std::vector<TrackState>(16);
    std::vector<Mission> missions; // GR-044: the viewer's own side's.
    std::vector<AircraftAboard> aircraft; // GR-050: the same.
    std::vector<SunkMarker> sunk; // GR-079: own losses, and enemies seen to go down.
    std::vector<BuoyMark> buoys; // GR-110: the viewer's own side's.
    std::vector<MineMark> mines; // GR-113: the same.
    // The orders a mission number stands for: the side's own for 0, or one that is gone.
    const Strategy& orders_of(uint8_t mission) const {
        for (const auto& m : missions) if (m.id == mission) return m.orders;
        return side_strategy;
    }
    bool truncated() const { return total_visible_tracks > track_count; }
};

// Defense in depth: exact tracks may only belong to the joined side.
// Foreign tracks must carry the existing side-neutral wire placeholder.
inline bool snapshot_matches_viewer(const SnapshotPacket& snapshot, Side side) {
    if (side != Side::Blue && side != Side::Red && side != Side::Neutral) return false;
    if (snapshot.type != PacketType::WorldSnapshot) return false;
    if (snapshot.track_count > snapshot.tracks.size() ||
        snapshot.track_count > MAX_SNAPSHOT_TRACKS) return false;
    for (size_t i = 0; i < snapshot.track_count; ++i) {
        const auto& t = snapshot.tracks[i];
        if (t.solution == ContactSolution::Exact) {
            if (t.side != side || t.affiliation != ContactAffiliation::Friendly) return false;
        } else if (t.side != Side::Neutral) return false;
    }
    return true;
}

// Diagnostics use a separate wire type and cannot pass a normal-side guard.
inline bool snapshot_is_debug_truth(const SnapshotPacket& snapshot) {
    if (snapshot.type != PacketType::DebugTruthSnapshot ||
        snapshot.track_count > snapshot.tracks.size() ||
        snapshot.track_count > MAX_SNAPSHOT_TRACKS) return false;
    for (size_t i = 0; i < snapshot.track_count; ++i) {
        const auto& t = snapshot.tracks[i];
        if (t.solution != ContactSolution::Exact ||
            (t.side != Side::Blue && t.side != Side::Red && t.side != Side::Neutral)) return false;
    }
    return true;
}

// A text packet is its type, the protocol version and JSON text.
inline constexpr size_t MAX_TEXT_PACKET = 512 * 1024;
inline std::vector<uint8_t> encode_text(PacketType type, const std::string& text) {
    const uint16_t version = NETWORK_PROTOCOL_VERSION;
    if (text.size() > MAX_TEXT_PACKET) return {};
    std::vector<uint8_t> bytes(3 + text.size());
    bytes[0] = static_cast<uint8_t>(type);
    std::memcpy(bytes.data() + 1, &version, sizeof(version));
    if (!text.empty()) std::memcpy(bytes.data() + 3, text.data(), text.size());
    return bytes;
}
inline bool decode_text(const void* data, size_t length, PacketType expected, std::string& text) {
    uint16_t version = 0;
    if (!data || length < 3 || length > MAX_TEXT_PACKET + 3 || *static_cast<const uint8_t*>(data) != static_cast<uint8_t>(expected)) return false;
    std::memcpy(&version, static_cast<const uint8_t*>(data) + 1, sizeof(version));
    if (version != NETWORK_PROTOCOL_VERSION) return false;
    text.assign(static_cast<const char*>(data) + 3, length - 3);
    return true;
}

inline std::vector<uint8_t> encode_snapshot(const SnapshotPacket& snapshot,
        PacketType expected = PacketType::WorldSnapshot) {
    if (snapshot.track_count > MAX_SNAPSHOT_TRACKS ||
        snapshot.track_count > snapshot.tracks.size() ||
        snapshot.total_visible_tracks < snapshot.track_count || snapshot.missions.size() > MAX_MISSIONS || snapshot.aircraft.size() > MAX_AIRCRAFT_ABOARD || snapshot.sunk.size() > MAX_SUNK_MARKERS || snapshot.buoys.size() > MAX_BUOY_MARKS || snapshot.mines.size() > MAX_MINE_MARKS ||
        !std::isfinite(snapshot.sim_time_sec) || snapshot.sim_time_sec < 0 ||
        !std::isfinite(snapshot.map_center_lat) || snapshot.map_center_lat < -90.0 || snapshot.map_center_lat > 90.0 ||
        !std::isfinite(snapshot.map_center_lon) || snapshot.map_center_lon < -180.0 || snapshot.map_center_lon > 180.0 ||
        snapshot.type != expected ||
        (expected != PacketType::WorldSnapshot &&
         (expected != PacketType::DebugTruthSnapshot || !snapshot_is_debug_truth(snapshot))) ||
        snapshot.protocol_version != NETWORK_PROTOCOL_VERSION) return {};
    const size_t payload = snapshot.track_count * sizeof(TrackState);
    const size_t missions = snapshot.missions.size() * sizeof(Mission);
    const size_t aircraft = snapshot.aircraft.size() * sizeof(AircraftAboard);
    const size_t sunk = snapshot.sunk.size() * sizeof(SunkMarker);
    const size_t buoys = snapshot.buoys.size() * sizeof(BuoyMark);
    const size_t mines = snapshot.mines.size() * sizeof(MineMark);
    std::vector<uint8_t> bytes(sizeof(SnapshotWireHeader) + payload + missions + aircraft + sunk + buoys + mines);
    SnapshotWireHeader header = snapshot;
    header.mission_count = static_cast<uint8_t>(snapshot.missions.size());
    header.aircraft_count = static_cast<uint16_t>(snapshot.aircraft.size());
    header.sunk_count = static_cast<uint16_t>(snapshot.sunk.size());
    header.buoy_count = static_cast<uint16_t>(snapshot.buoys.size());
    header.mine_count = static_cast<uint16_t>(snapshot.mines.size());
    std::memcpy(bytes.data(), &header, sizeof(header));
    if (payload) std::memcpy(bytes.data() + sizeof(SnapshotWireHeader), snapshot.tracks.data(), payload);
    if (missions) std::memcpy(bytes.data() + sizeof(SnapshotWireHeader) + payload, snapshot.missions.data(), missions);
    if (aircraft) std::memcpy(bytes.data() + sizeof(SnapshotWireHeader) + payload + missions, snapshot.aircraft.data(), aircraft);
    if (sunk) std::memcpy(bytes.data() + bytes.size() - mines - buoys - sunk, snapshot.sunk.data(), sunk);
    if (buoys) std::memcpy(bytes.data() + bytes.size() - mines - buoys, snapshot.buoys.data(), buoys);
    if (mines) std::memcpy(bytes.data() + bytes.size() - mines, snapshot.mines.data(), mines);
    return bytes;
}
inline bool decode_snapshot(const void* data, size_t length, SnapshotPacket& output,
        PacketType expected = PacketType::WorldSnapshot) {
    if (!data || length < sizeof(SnapshotWireHeader)) return false;
    SnapshotWireHeader header{};
    std::memcpy(&header, data, sizeof(header));
    if ((expected != PacketType::WorldSnapshot && expected != PacketType::DebugTruthSnapshot) ||
        header.type != expected || header.protocol_version != NETWORK_PROTOCOL_VERSION ||
        header.track_count > MAX_SNAPSHOT_TRACKS || header.total_visible_tracks < header.track_count ||
        !std::isfinite(header.sim_time_sec) || header.sim_time_sec < 0 || !std::isfinite(header.turn_left_sec) || !std::isfinite(header.turn_end_sec) ||
        !std::isfinite(header.map_center_lat) || header.map_center_lat < -90.0 || header.map_center_lat > 90.0 ||
        !std::isfinite(header.map_center_lon) || header.map_center_lon < -180.0 || header.map_center_lon > 180.0 ||
        header.mission_count > MAX_MISSIONS || header.aircraft_count > MAX_AIRCRAFT_ABOARD || header.sunk_count > MAX_SUNK_MARKERS || header.buoy_count > MAX_BUOY_MARKS || header.mine_count > MAX_MINE_MARKS ||
        length != sizeof(header) + header.track_count * sizeof(TrackState) + header.mission_count * sizeof(Mission) +
            header.aircraft_count * sizeof(AircraftAboard) + header.sunk_count * sizeof(SunkMarker) + header.buoy_count * sizeof(BuoyMark) + header.mine_count * sizeof(MineMark)) return false;
    SnapshotPacket decoded;
    static_cast<SnapshotWireHeader&>(decoded) = header;
    decoded.tracks.resize(header.track_count);
    if (header.track_count) std::memcpy(decoded.tracks.data(), static_cast<const uint8_t*>(data) + sizeof(header),
                                       header.track_count * sizeof(TrackState));
    decoded.missions.resize(header.mission_count);
    if (header.mission_count) std::memcpy(decoded.missions.data(), static_cast<const uint8_t*>(data) + sizeof(header) +
        header.track_count * sizeof(TrackState), header.mission_count * sizeof(Mission));
    decoded.aircraft.resize(header.aircraft_count);
    if (header.aircraft_count) std::memcpy(decoded.aircraft.data(), static_cast<const uint8_t*>(data) + sizeof(header) +
        header.track_count * sizeof(TrackState) + header.mission_count * sizeof(Mission), header.aircraft_count * sizeof(AircraftAboard));
    decoded.sunk.resize(header.sunk_count);
    if (header.sunk_count) std::memcpy(decoded.sunk.data(), static_cast<const uint8_t*>(data) + length -
        header.mine_count * sizeof(MineMark) - header.buoy_count * sizeof(BuoyMark) - header.sunk_count * sizeof(SunkMarker), header.sunk_count * sizeof(SunkMarker));
    decoded.buoys.resize(header.buoy_count);
    if (header.buoy_count) std::memcpy(decoded.buoys.data(), static_cast<const uint8_t*>(data) + length - header.mine_count * sizeof(MineMark) - header.buoy_count * sizeof(BuoyMark), header.buoy_count * sizeof(BuoyMark));
    decoded.mines.resize(header.mine_count);
    if (header.mine_count) std::memcpy(decoded.mines.data(), static_cast<const uint8_t*>(data) + length - header.mine_count * sizeof(MineMark), header.mine_count * sizeof(MineMark));
    for (auto& field : decoded.mines) {
        if (!std::isfinite(field.from_lon) || !std::isfinite(field.from_lat) || !std::isfinite(field.to_lon) || !std::isfinite(field.to_lat) || !std::isfinite(field.depth_nm)) return false;
        field.name[sizeof(field.name) - 1] = '\0';
    }
    for (const auto& buoy : decoded.buoys) if (!std::isfinite(buoy.lon) || !std::isfinite(buoy.lat)) return false;
    for (auto& marker : decoded.sunk) {
        if (!std::isfinite(marker.lon) || !std::isfinite(marker.lat)) return false;
        marker.label[sizeof(marker.label) - 1] = marker.symbol[sizeof(marker.symbol) - 1] = '\0';
    }
    for (auto& plane : decoded.aircraft) plane.name[sizeof(plane.name) - 1] = plane.tactical[sizeof(plane.tactical) - 1] = plane.nationality[sizeof(plane.nationality) - 1] = plane.class_name[sizeof(plane.class_name) - 1] = '\0';
    const auto end_names = [](Strategy& s) { s.style.key[sizeof(s.style.key) - 1] = s.style.name[sizeof(s.style.name) - 1] = '\0'; };
    end_names(decoded.side_strategy);
    for (auto& mission : decoded.missions) { mission.name[sizeof(mission.name) - 1] = '\0'; end_names(mission.orders); }
    // The sender is untrusted: every consumer indexes these arrays by count
    // and reads these names as C strings.
    decoded.recent_event[sizeof(decoded.recent_event) - 1] = '\0';
    for (auto& track : decoded.tracks) {
        if (track.sensor_count > MAX_TRACK_SENSORS) track.sensor_count = MAX_TRACK_SENSORS;
        if (track.follow_count > MAX_FOLLOWED) track.follow_count = MAX_FOLLOWED;
        if (track.route_count > MAX_ROUTE_POINTS) track.route_count = MAX_ROUTE_POINTS;
        if (track.weapon_count > MAX_TRACK_WEAPONS) track.weapon_count = MAX_TRACK_WEAPONS;
        track.label[sizeof(track.label) - 1] = track.group_name[sizeof(track.group_name) - 1] = track.tactical[sizeof(track.tactical) - 1] = '\0';
        track.nationality[sizeof(track.nationality) - 1] = '\0';
        track.voyage_from[sizeof(track.voyage_from) - 1] = track.voyage_to[sizeof(track.voyage_to) - 1] = '\0';
        track.class_name[sizeof(track.class_name) - 1] = '\0';
        track.claim[sizeof(track.claim) - 1] = track.callsign[sizeof(track.callsign) - 1] = track.signal[sizeof(track.signal) - 1] = '\0';
        track.weapon_name[sizeof(track.weapon_name) - 1] = '\0';
        track.alt_weapon_name[sizeof(track.alt_weapon_name) - 1] = '\0';
        for (auto& sensor : track.sensors) sensor.name[sizeof(sensor.name) - 1] = '\0';
        for (auto& weapon : track.weapons) weapon.name[sizeof(weapon.name) - 1] = '\0';
        if (track.mine_kinds > MAX_MINE_KINDS) track.mine_kinds = MAX_MINE_KINDS;
        for (auto& mine : track.mines) mine.name[sizeof(mine.name) - 1] = '\0';
    }
    if (expected == PacketType::DebugTruthSnapshot && !snapshot_is_debug_truth(decoded)) return false;
    output = std::move(decoded);
    return true;
}
