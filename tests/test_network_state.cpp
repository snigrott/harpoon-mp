#include "miles.hpp"
#include "player_name.hpp"
#include "version_info.hpp"
#include "sim_core.hpp"
#include "display_history.hpp"
#include "rate_limiter.hpp"
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"network test line %d: %s\n",__LINE__,#x); std::abort(); } } while (false)
int main() {
    for (unsigned count : {0u, 6u, 20u, 50u, 100u, 250u, 512u, 520u}) {
        Simulation sim; miles::map = {};
        Entity hidden{}; hidden.id = 9999; hidden.side = Side::Red;
        sim.entities.push_back(hidden);
        for (unsigned i = 0; i < count; ++i) {
            Entity e{}; e.id = i+1; e.side = Side::Blue;
            sim.entities.push_back(e);
        }
        auto snap = sim.build_snapshot(Side::Blue);
        CHECK(snap.total_visible_tracks == count);
        CHECK(snap.track_count == std::min<unsigned>(count, MAX_SNAPSHOT_TRACKS));
        CHECK(snap.truncated() == (count > MAX_SNAPSHOT_TRACKS));
        auto bytes = encode_snapshot(snap);
        CHECK(bytes.size() == sizeof(SnapshotWireHeader) + snap.track_count * sizeof(TrackState));
        SnapshotPacket decoded;
        CHECK(decode_snapshot(bytes.data(), bytes.size(), decoded));
        CHECK(decoded.total_visible_tracks == count);
        CHECK(decoded.tracks.size() == snap.track_count);
        for (unsigned i = 0; i < decoded.track_count; ++i) CHECK(decoded.tracks[i].id == i+1);
        if (snap.track_count) {
            snap.tracks[0].fcs_quality = FireControlQuality::Positional;
            snap.tracks[0].esm_observer1_id = 5;
            snap.tracks[0].esm_receiver1_id = 19;
            auto quality_bytes = encode_snapshot(snap);
            SnapshotPacket quality_decoded;
            CHECK(decode_snapshot(quality_bytes.data(), quality_bytes.size(), quality_decoded));
            CHECK(quality_decoded.tracks[0].fcs_quality == FireControlQuality::Positional);
            CHECK(quality_decoded.tracks[0].esm_observer1_id == 5);
            CHECK(quality_decoded.tracks[0].esm_receiver1_id == 19);
        }
        CHECK(!decode_snapshot(bytes.data(), bytes.size()-1, decoded));
        CHECK(decoded.track_count == snap.track_count);
        auto wrong = snap; wrong.protocol_version--;
        CHECK(encode_snapshot(wrong).empty());
        SnapshotWireHeader bad{}; bad.track_count = MAX_SNAPSHOT_TRACKS+1;
        CHECK(!decode_snapshot(&bad, sizeof bad, decoded));
    }
    // Server-truth packets are independent of normal player snapshots.
    {
        Simulation sim; miles::map = {};
        for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            Entity e{};
            e.id = static_cast<uint32_t>(sim.entities.size() + 1);
            e.side = side;
            to_east(e.lon) = 10.0 * e.id;
            to_north(e.lat) = -5.0 * e.id;
            e.speed_kts = 12.0;
            std::snprintf(e.name, sizeof(e.name), "Ship %u", e.id);
            sim.entities.push_back(e);
        }
        Entity missile{};
        missile.id = 4;
        missile.side = Side::Red;
        missile.is_missile = true;
        sim.entities.push_back(missile);
        Entity dead{};
        dead.id = 5;
        dead.alive = false;
        sim.entities.push_back(dead);
        auto truth = sim.build_debug_truth_snapshot();
        CHECK(truth.track_count == 4 && truth.total_visible_tracks == 4);
        CHECK(snapshot_is_debug_truth(truth));
        for (size_t i = 0; i < truth.track_count; ++i) {
            const auto& t = truth.tracks[i];
            const auto& e = sim.entities[i];
            CHECK(t.id == e.id && t.side == e.side);
            CHECK(east(t.lon) == east(e.lon) && north(t.lat) == north(e.lat));
            CHECK(t.is_missile == e.is_missile);
            CHECK(t.solution == ContactSolution::Exact);
        }
        CHECK(encode_snapshot(truth).empty());
        const auto bytes = encode_snapshot(truth, PacketType::DebugTruthSnapshot);
        CHECK(!bytes.empty());
        SnapshotPacket decoded;
        CHECK(!decode_snapshot(bytes.data(), bytes.size(), decoded));
        CHECK(decode_snapshot(bytes.data(), bytes.size(), decoded, PacketType::DebugTruthSnapshot));
        for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            CHECK(!snapshot_matches_viewer(decoded, side));
            auto normal = sim.build_snapshot(side);
            CHECK(snapshot_matches_viewer(normal, side));
            CHECK(!snapshot_is_debug_truth(normal));
            CHECK(normal.track_count == (side == Side::Red ? 2 : 1));
            for (size_t i = 0; i < normal.track_count; ++i)
                CHECK(normal.tracks[i].side == side);
        }
        truth.tracks[0].solution = ContactSolution::BearingOnly;
        CHECK(encode_snapshot(truth, PacketType::DebugTruthSnapshot).empty());
        DebugViewRequestPacket request{};
        request.enabled = 1;
        CHECK(!debug_view_request_allowed(request, false, true));
        CHECK(!debug_view_request_allowed(request, true, false));
        CHECK(debug_view_request_allowed(request, true, true));
        request.enabled = 2;
        CHECK(!debug_view_request_allowed(request, true, true));
        request.enabled = 0;
        CHECK(debug_view_request_allowed(request, true, true));
        request.protocol_version--;
        CHECK(!debug_view_request_allowed(request, true, true));
    }
    // Each player side owns only its own exact tracks. Both foreign sides
    // remain absent until independently observed by that viewer.
    {
        Side parsed = Side::Blue;
        CHECK(parse_player_side("neutral", parsed) && parsed == Side::Neutral);
        CHECK(parse_player_side("RED", parsed) && parsed == Side::Red);
        CHECK(!parse_player_side("neutrl", parsed) && parsed == Side::Red);
        for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            JoinPacket request{PacketType::JoinSide, side};
            CHECK(evaluate_join(request, false) == JoinResultCode::Accepted);
        }
        Simulation privacy; miles::map = {};
        Entity blue{}, red{}, neutral{};
        blue.id = 1; blue.side = Side::Blue; to_east(blue.lon) = 11;
        red.id = 2; red.side = Side::Red; to_east(red.lon) = 22;
        neutral.id = 3; neutral.side = Side::Neutral; to_east(neutral.lon) = 33;
        std::snprintf(blue.name, sizeof blue.name, "Blue own unit");
        std::snprintf(red.name, sizeof red.name, "Red own unit");
        std::snprintf(neutral.name, sizeof neutral.name, "Neutral own unit");
        privacy.entities = {blue, red, neutral};
        for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            auto snapshot = privacy.build_snapshot(side);
            CHECK(snapshot.track_count == 1);
            CHECK(snapshot.tracks[0].solution == ContactSolution::Exact);
            CHECK(snapshot.tracks[0].side == side);
            CHECK(snapshot_matches_viewer(snapshot, side));
            for (Side other : {Side::Blue, Side::Red, Side::Neutral})
                if (other != side) CHECK(!snapshot_matches_viewer(snapshot, other));
        }
        // Neutral reports for BOTH foreign sides, with independent estimates,
        // may be shown, but cannot disclose either side's own-unit identity.
        unsigned next_handle = 1001;
        for (const Entity& entity : {blue, red}) {
            SideContact contact{};
            contact.target_id = entity.id;
            contact.public_handle = next_handle++;
            contact.track_number = entity.id;
            contact.kind = ContactKind::ActiveRadar;
            to_east(contact.estimated_lon) = east(entity.lon) + 0.5;
            privacy.neutral_contacts[entity.id] = contact;
        }
        auto snapshot = privacy.build_snapshot(Side::Neutral);
        CHECK(snapshot.track_count == 3);
        CHECK(snapshot_matches_viewer(snapshot, Side::Neutral));
        for (size_t i = 0; i < snapshot.track_count; ++i) {
            const auto& track = snapshot.tracks[i];
            if (track.solution == ContactSolution::Exact) {
                CHECK(track.id == neutral.id && east(track.lon) == east(neutral.lon));
                CHECK(std::string(track.label) == "Neutral own unit");
            } else {
                CHECK(track.side == Side::Neutral && !track.platform_identified);
                CHECK(std::string(track.label) != "Blue own unit");
                CHECK(std::string(track.label) != "Red own unit");
                CHECK((track.id == 1001 && std::abs(east(track.lon) - 11.5f) < 1e-4) ||
                      (track.id == 1002 && std::abs(east(track.lon) - 22.5f) < 1e-4));
            }
        }
        CHECK(privacy.build_snapshot(Side::Blue).track_count == 1);
        CHECK(privacy.build_snapshot(Side::Red).track_count == 1);
    }
    {   // GR-067: names.
        using player_name::assign; using player_name::tidy;
        CHECK(tidy("  Anna   Lind ") == "Anna Lind" && tidy("Åsa") == "Åsa" && tidy("山田") == "山田" && tidy("").empty());
        CHECK(tidy("[RED] <b>X\n: \"\x7f") == "RED bX"); // Nothing that looks like the game's own messages.
        CHECK(tidy("a\xE2\x80\xAE" "b\xC2\x85" "c\xEF\xBB\xBF") == "abc"); // Nothing that turns or hides text.
        CHECK(tidy("a\xFF\xC3") == "a" && tidy("\xC0\xAF\xED\xA0\x80").empty()); // Not UTF-8.
        const std::string cut = tidy(std::string(23, 'x') + "Å");
        CHECK(cut.size() == 23 && tidy(std::string(99, 'x')).size() == player_name::MAX_BYTES); // Never half a letter.
        const auto taken = [](const std::string& name) { const auto low = player_name::lower(name); return low == "anna" || low == "player 1" || low == "anna (2)"; };
        CHECK(assign("Boris", taken) == "Boris" && assign("ANNA", taken) == "ANNA (3)" && assign("", taken) == "Player 2" && assign("\n", taken) == "Player 2");
    }
    JoinPacket join{PacketType::JoinSide, Side::Blue};
    {   // Versions: one number while they agree, both when they do not.
        const VersionInfo client{"2.5", "abc1234"};
        CHECK(version_title(client, {}) == "2.5");
        CHECK(version_title(client, {"2.5", "fff0000"}) == "2.5" && !same_build(client, {"2.5", "fff0000"}));
        CHECK(version_title(client, {"2.6", "abc1234"}) == "2.5 (server 2.6)");
        CHECK(version_mismatch_text(client, {"2.4", "x"}).find("server is version 2.4") != std::string::npos);
        CHECK(version_mismatch_text(client, {}).find("different builds") != std::string::npos);
        const auto back = read_version_packet(make_version_packet({"2.5", "abc1234+"}));
        CHECK(back.number == "2.5" && back.build == "abc1234+");
        ServerVersionPacket hostile{};
        std::memset(hostile.number, 'A', sizeof(hostile.number)); // Not terminated.
        std::memcpy(hostile.build, "<b>1\n", 5);
        CHECK(read_version_packet(hostile).number.size() == sizeof(hostile.number));
        CHECK(read_version_packet(hostile).build == "b1");
    }
    CHECK(evaluate_join(join,false) == JoinResultCode::Accepted);
    CHECK(evaluate_join(join,true) == JoinResultCode::AlreadyJoined);
    join.side = static_cast<Side>(99);
    CHECK(evaluate_join(join,false) == JoinResultCode::InvalidSide);
    join.protocol_version--;
    CHECK(evaluate_join(join,false) == JoinResultCode::ProtocolMismatch);
    Simulation orders; miles::map = {};
    CommandPacket order{};
    for (size_t i=0; i<Simulation::MAX_PENDING_ORDERS; ++i) CHECK(orders.queue_command(Side::Blue,order));
    CHECK(!orders.queue_command(Side::Blue,order));
    CHECK(orders.pending_order_count() == Simulation::MAX_PENDING_ORDERS);
    orders.tick(0.1);
    CHECK(orders.pending_order_count() == 0);
    DisplayHistory history;
    SnapshotPacket first{}; first.track_count=1; first.total_visible_tracks=1;
    first.tracks[0].id=1; first.tracks[0].solution=ContactSolution::RadarTrack; history.update(first);
    SnapshotPacket truncated{}; truncated.total_visible_tracks=1; truncated.sim_time_sec=1;
    history.update(truncated);
    CHECK(history.records.at(1).current);
    truncated.total_visible_tracks=0; truncated.sim_time_sec=2;
    history.update(truncated);
    CHECK(!history.records.at(1).current);
    // A subsequent scenario must not replay the preceding run's event history.
    Simulation reload; miles::map = {};
    const std::filesystem::path scenario = HARPOON_TEST_DATABASE;
    if (!miles::load(reload, scenario.string().c_str(), HARPOON_SOURCE_DIR))
        std::fprintf(stderr, "network scenario load error: %s\n", reload.load_error.c_str());
    CHECK(reload.load_error.empty());
    reload.queue_side_event(Side::Blue, "previous session marker");
    CHECK(miles::load(reload, scenario.string().c_str(), HARPOON_SOURCE_DIR));
    for (const auto& event : reload.events_for_side(Side::Blue)) CHECK(event.text != "previous session marker");

    // A hostile sender cannot make consumers index past the fixed arrays or
    // read names that are not terminated.
    {
        SnapshotPacket hostile;
        hostile.track_count = 1; hostile.total_visible_tracks = 1;
        TrackState track{};
        track.sensor_count = 255; track.weapon_count = 255;
        std::memset(track.label, 'A', sizeof(track.label));
        for (auto& sensor : track.sensors) std::memset(sensor.name, 'B', sizeof(sensor.name));
        for (auto& weapon : track.weapons) std::memset(weapon.name, 'C', sizeof(weapon.name));
        hostile.tracks = {track};
        const auto wire = encode_snapshot(hostile);
        SnapshotPacket safe;
        CHECK(decode_snapshot(wire.data(), wire.size(), safe));
        const auto& t = safe.tracks[0];
        CHECK(t.sensor_count == MAX_TRACK_SENSORS && t.weapon_count == MAX_TRACK_WEAPONS);
        CHECK(std::strlen(t.label) == sizeof(t.label) - 1);
        CHECK(std::strlen(t.sensors[MAX_TRACK_SENSORS - 1].name) == sizeof(t.sensors[0].name) - 1);
        CHECK(std::strlen(t.weapons[MAX_TRACK_WEAPONS - 1].name) == sizeof(t.weapons[0].name) - 1);
    }
    // Players see the real number of rounds, however many the database gives (once capped at 255).
    {
        const std::filesystem::path root = HARPOON_SOURCE_DIR;
        const auto read = [](const std::filesystem::path& file) { nlohmann::json j; std::ifstream(file) >> j; return j; };
        std::map<int, std::string> weapon_names;
        for (const auto& file : std::filesystem::directory_iterator(root / "database" / "weapons")) {
            if (file.path().extension() != ".json") continue;
            const auto record = read(file.path());
            if (record.contains("weapon_id")) weapon_names[record.at("weapon_id").get<int>()] = record.at("name").get<std::string>();
        }
        std::map<uint32_t, std::map<std::string, uint32_t>> expected; // Unit, weapon as sent, rounds in the database.
        auto file = read(scenario);
        file["units"] = nlohmann::json::array();
        for (auto& side : file["sides"]) side.erase("missions");
        for (const auto& entry : std::filesystem::directory_iterator(root / "database" / "ships")) {
            if (entry.path().extension() != ".json") continue;
            const auto record = read(entry.path());
            std::map<std::string, uint32_t> many;
            for (const auto& weapon : record.value("weapons", nlohmann::json::array()))
                if (weapon.at("quantity").get<int>() > 255) many[weapon_names.at(weapon.at("weapon_id").get<int>()).substr(0, sizeof(WeaponState::name) - 1)] += weapon.at("quantity").get<uint32_t>();
            if (many.empty()) continue;
            const uint32_t id = static_cast<uint32_t>(expected.size() + 1);
            expected[id] = many;
            file["units"].push_back({{"unit_id", id}, {"ship_id", record.at("ship_id")}, {"name", "Ship " + std::to_string(id)}, {"side", "BLUE"},
                {"position", {{"x_nm", 5.0 * id}, {"y_nm", 0}}}, {"navigation", {{"heading_deg", 0}, {"speed_kts", 10}}}});
        }
        CHECK(expected.size() > 40);
        Simulation sim; miles::map = {};
        CHECK(miles::load_json(sim, file, root));
        const auto received = [&] {
            const auto wire = encode_snapshot(sim.build_snapshot(Side::Blue));
            SnapshotPacket got;
            CHECK(decode_snapshot(wire.data(), wire.size(), got));
            return got;
        };
        const auto weapon_of = [](const SnapshotPacket& view, uint32_t id, const std::string& name) {
            for (size_t i = 0; i < view.track_count; ++i)
                for (size_t w = 0; view.tracks[i].id == id && w < view.tracks[i].weapon_count; ++w)
                    if (view.tracks[i].weapons[w].name == name) return view.tracks[i].weapons[w];
            std::fprintf(stderr, "unit %u: %s was not sent\n", id, name.c_str());
            std::abort();
        };
        auto view = received();
        for (const auto& [id, weapons] : expected)
            for (const auto& [name, rounds] : weapons) {
                const auto sent = weapon_of(view, id, name);
                CHECK(sent.ammo == rounds && sent.max_ammo == rounds);
            }
        // Fired rounds count from the real number, and no size of magazine is too large.
        auto& gun = sim.entities.front().weapon_inventory.front();
        gun.quantity = 99999; gun.max_quantity = 100000;
        const auto sent = weapon_of(received(), sim.entities.front().id, gun.name.substr(0, sizeof(WeaponState::name) - 1));
        CHECK(sent.ammo == 99999 && sent.max_ammo == 100000);
    }
    {
        const auto start = RateLimiter::Clock::time_point{} + std::chrono::hours(1);
        RateLimiter limiter(10.0, 3.0, start);
        CHECK(limiter.allow(start) && limiter.allow(start) && limiter.allow(start) && !limiter.allow(start));
        CHECK(limiter.allow(start + std::chrono::milliseconds(101)));
        CHECK(!limiter.allow(start + std::chrono::milliseconds(102)));
    }
}
