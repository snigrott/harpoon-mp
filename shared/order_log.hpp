#pragma once

#include "protocol.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

// GR-066: what each side's players have ordered and what became of it. Kept by the
// simulation, so a saved game brings it back (GR-063). Nobody sees another side's.
namespace order_log {

enum class Status : uint8_t { Waiting = 0, Done = 1, Refused = 2 };
inline const char* name(Status status) {
    return status == Status::Waiting ? "Waiting" : status == Status::Done ? "Carried out" : "Refused";
}

struct Record {
    uint64_t id = 0;       // Counts from 1 for each side.
    uint64_t revision = 0; // Grows with every change, so a client can be sent what is new.
    double given_sec = 0.0;
    std::string unit, order, result;
    Status status = Status::Waiting;
    std::string by; // GR-067: the player who gave it, if known.
};

class Log {
public:
    static constexpr size_t LIMIT = 200; // For each side. The game file keeps them all.

    std::string speaker; // Whose order comes next.

    uint64_t add(Side side, double time, std::string unit, std::string order) {
        Book& book = books_[static_cast<size_t>(side)];
        book.records.push_back({++book.last_id, ++book.last_revision, time, std::move(unit), std::move(order), {}, Status::Waiting, speaker});
        if (book.records.size() > LIMIT) book.records.pop_front();
        return book.last_id;
    }
    void finish(Side side, uint64_t id, Status status, std::string result) {
        Book& book = books_[static_cast<size_t>(side)];
        for (auto record = book.records.rbegin(); record != book.records.rend(); ++record) {
            if (record->id != id) continue;
            record->status = status;
            record->result = std::move(result);
            record->revision = ++book.last_revision;
            return;
        }
    }
    uint64_t revision(Side side) const { return books_[static_cast<size_t>(side)].last_revision; }
    std::vector<Record> since(Side side, uint64_t revision) const {
        std::vector<Record> changed;
        for (const auto& record : books_[static_cast<size_t>(side)].records) if (record.revision > revision) changed.push_back(record);
        return changed;
    }

private:
    struct Book { std::deque<Record> records; uint64_t last_id = 0, last_revision = 0; };
    std::array<Book, 3> books_;
};

// The unit as it was before the order, as far as an order can change it.
struct Before { double course = 0.0, speed_kts = 0.0; bool aircraft = false; };

inline const char* mode_name(EmconMode mode) {
    return mode == EmconMode::Active ? "on" : mode == EmconMode::Passive ? "off" : "intermittent";
}

// In words. contact and weapon: as the side itself calls them, or empty.
inline std::string describe(const CommandPacket& c, const Before& before, const std::string& contact, const std::string& weapon) {
    std::vector<std::string> parts;
    const auto say = [&](const char* format, auto... values) {
        char text[128];
        std::snprintf(text, sizeof(text), format, values...);
        parts.emplace_back(text);
    };
    const std::string at = contact.empty() ? std::string{} : " at " + contact;
    if (c.doctrine_scope != DoctrineScope::None)
        return std::string("Rules of engagement for ") + (c.doctrine_scope == DoctrineScope::Side ? "the side" : c.doctrine_scope == DoctrineScope::Mission ? "a mission" : "this unit");
    if (c.torpedo_id) return c.set_path ? "New path for a torpedo" : "New speed for a torpedo";
    switch (c.air_order) {
        case AirOrder::None: break;
        case AirOrder::Prepare: return "Make ready";
        case AirOrder::Launch: return "Launch";
        case AirOrder::StandDown: return "Stand down";
        case AirOrder::Return: return "Return to base";
        case AirOrder::Refuel: return "Refuel";
        case AirOrder::Patrol: return c.follow_count ? "Air patrol" : "End the air patrol";
    }
    if (c.change_tube) return "Load " + (weapon.empty() ? std::string("a weapon") : weapon) + " into tube " + std::to_string(c.change_tube);
    if (c.set_callsign) return "Change its callsign";
    if (c.group_order != GroupOrder::None) return c.group_order == GroupOrder::Join ? "Join a group" : c.group_order == GroupOrder::Leave ? "Leave its group" : c.group_order == GroupOrder::Name ? "Name its group" : "Split its group";
    if (c.call_up) return "Come up and report";
    if (c.drop_buoy != BuoyKind::None) return c.drop_buoy == BuoyKind::Active ? "Drop an active sonobuoy" : "Drop a passive sonobuoy";
    if (c.lay_mines) return c.lay_mines == 1 ? "Lay a line of mines" : c.lay_mines == 3 ? "Go on with the work on mines" : "Stop laying mines";
    if (c.mark_mines) return c.mark_mines == 1 ? "Mark a mined area" : c.mark_mines == 2 ? "Mark a safe lane" : c.mark_mines == 3 ? "Take away a mark for mines" : c.mark_mines == 4 ? "Switch a minefield on" : "Switch a minefield off";
    if (c.sweep_mines) return c.sweep_mines == 1 ? c.sweep_gear == 8 ? "Hunt mines" : "Sweep mines" : "Stop sweeping mines";
    if (c.ask_identity) return "Ask " + (contact.empty() ? std::string("a contact") : contact) + " who it is";
    if (c.set_contact_affiliation) {
        static const char* const names[] = {"unknown", "friendly", "neutral", "hostile"};
        return "Mark " + (contact.empty() ? std::string("a contact") : contact) + " as " + names[static_cast<unsigned>(c.contact_affiliation) & 3];
    }
    if (c.set_follow) return !c.follow_count ? "Stop following" : c.station == Station::AnySide ? "Follow" : "Take station";
    if (c.computer_order != SwitchOrder::Preserve) return c.computer_order == SwitchOrder::On ? "Hand over to the computer" : "Take back from the computer";
    if (c.fire_missile) parts.push_back("Fire " + (weapon.empty() ? std::string("a weapon") : weapon) + at);
    if (c.fire_gun) parts.push_back("Fire the gun" + at);
    if (c.deploy_chaff) parts.emplace_back("Chaff");
    if (c.ram) parts.push_back("Ram " + contact);
    if (c.emergency_blow) parts.emplace_back("Emergency blow");
    if (c.crash_dive) parts.emplace_back("Crash dive");
    if (c.new_course && std::abs(c.target_heading_deg - before.course) > 0.05) say("Course %03.0f°", static_cast<double>(c.target_heading_deg));
    if (std::abs(c.target_speed_kts - before.speed_kts) > 0.05) say("Speed %g kt", std::round(c.target_speed_kts * 10.0) / 10.0);
    if (c.set_elevation) {
        if (before.aircraft) say("Altitude %.0f ft", c.target_elevation_m / 0.3048);
        else if (c.target_elevation_m < 0.0f) say("Depth %.0f m", -static_cast<double>(c.target_elevation_m));
        else parts.emplace_back("Surface");
    }
    if (c.helm != HelmMode::Preserve) parts.emplace_back("Helm");
    if (c.mast_order != MastOrder::Preserve) parts.emplace_back("Mast");
    if (c.wire_order != MastOrder::Preserve) parts.emplace_back("Wire antenna");
    if (c.snorkel_order != MastOrder::Preserve) parts.emplace_back("Snorkel");
    if (c.emcon_order != EmconModeOrder::Preserve) parts.push_back(std::string("All radars ") + (c.emcon_order == EmconModeOrder::Follow ? "as the mission says" : mode_name(static_cast<EmconMode>(static_cast<int>(c.emcon_order) - 1))));
    if (c.set_sensor_emcon) parts.push_back(std::string("One sensor ") + mode_name(c.sensor_emcon));
    if (c.jam_radars != SwitchOrder::Preserve) return c.jam_radars == SwitchOrder::On ? "Jam radars" : "Stop jamming radars";
    if (c.lay_chaff != SwitchOrder::Preserve) return c.lay_chaff == SwitchOrder::On ? "Lay chaff" : "Stop laying chaff";
    if (c.link_jammer_order != SwitchOrder::Preserve) parts.push_back(std::string("Link jammer ") + (c.link_jammer_order == SwitchOrder::On ? "on" : "off"));
    if (c.press_on_order != SwitchOrder::Preserve) parts.push_back(c.press_on_order == SwitchOrder::On ? "Press on in heavy seas" : "Slow down in heavy seas");
    std::string text;
    for (const auto& part : parts) text += (text.empty() ? "" : ", ") + part;
    return text.empty() ? "Carry on" : text;
}

// What the unit answered while its order was carried out.
struct Answer {
    Side side;
    bool refused = false;
    std::string text;

    // line: a message as its side sees it, or one about its own unit.
    void hear(const std::string& line) {
        std::string body = line;
        if (body.rfind("[T+", 0) == 0) if (const auto end = body.find("] "); end != std::string::npos) body.erase(0, end + 2);
        const bool no = body.find("REJECTED: ") != std::string::npos || body.find("cannot") != std::string::npos ||
            body.find("not received") != std::string::npos || body.find("must slow") != std::string::npos;
        if (!text.empty() && (refused || !no)) return; // The first answer counts, or the first refusal.
        refused = refused || no;
        if (const auto colon = body.find(": "); colon != std::string::npos) body.erase(0, colon + 2);
        const std::string tag = std::string("[") + player_side_name(side) + "] ";
        if (body.rfind(tag, 0) == 0) body.erase(0, tag.size());
        text = body;
    }
};

} // namespace order_log
