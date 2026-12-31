#pragma once
#include "protocol.hpp"
#include <cmath>
#include <string>

// How a unit's communications are shown to its own side (GR-082). Words and colors only.
namespace link_presentation {

// Good: reports all the time. Timed: at intervals. Listening: hears, says nothing. Lost: neither.
enum class State { Good, Timed, Listening, Lost };
struct Status { State state = State::Good; std::string text; };

// "20 s", "1 min 40 s", "12 min".
inline std::string span(double seconds) {
    const long s = std::lround(std::max(0.0, seconds));
    if (s < 60) return std::to_string(s) + " s";
    if (s < 300 && s % 60) return std::to_string(s / 60) + " min " + std::to_string(s % 60) + " s";
    return std::to_string(s / 60) + " min";
}

inline Status radio_status(const TrackState& own) {
    if (own.unmanned_control == 4) return {State::Lost, "No control link"};
    if (own.unmanned_control) return {State::Good, "Control link"};
    const std::string link = own.link_name[0] ? own.link_name : "Voice and teletype";
    switch (own.radio) {
        case RadioState::Wire: return {State::Listening, "Wire antenna: hears, cannot send"};
        case RadioState::Silent: return {State::Listening, "Radio silence: hears, does not report"};
        case RadioState::CutOff: {
            std::string text = own.last_heard_sec < 0.0f ? "No contact" : "No contact, last heard " + span(own.last_heard_sec) + " ago";
            if (!own.is_submarine) return {State::Lost, text};
            if (own.wire_streamed && own.wire_ready_sec > 0.0f) text += ". Wire antenna ready in " + span(own.wire_ready_sec);
            else if (own.wire_streamed) text += ". Too deep for the wire antenna, which works down to " + std::to_string(std::lround(own.wire_max_m)) + " m";
            else text += own.wire_max_kts > 0.0f ? ". Raise the mast, or stream the wire antenna to receive" : ". Raise the mast";
            return {State::Lost, text};
        }
        case RadioState::Jammed: return {State::Lost, "Radio jammed: hears nothing" + (own.last_heard_sec < 0.0f ? std::string() : ", last heard " + span(own.last_heard_sec) + " ago")}; // GR-124.
        case RadioState::Reports: break;
    }
    if (own.report_every_sec <= 0.0f) return {State::Good, link + ", reporting all the time"};
    if (own.report_every_sec <= 60.0f) return {State::Good, link + ", reporting every " + span(own.report_every_sec)};
    return {State::Timed, link + ", next report in " + span(own.next_report_sec)};
}

inline Status status(const TrackState& own) {
    Status result = radio_status(own);
    if (own.orders_waiting) result.text += ". " + std::to_string(own.orders_waiting) + (own.orders_waiting == 1 ? " order waits" : " orders wait") + " for it to hear again"; // GR-124.
    return result;
}

inline const char* by(uint8_t report_link) { // In the order of game_comms::Link, and the lamp after it.
    constexpr const char* words[]{"", "by voice", "by slow data link", "by data link", "by real-time data link", "", "by signal lamp"};
    return report_link < 7 ? words[report_link] : "";
}
inline constexpr uint8_t LAMP = 6;

// Who sees a contact, and how the others hear of it. Empty with nobody to tell.
inline std::string source(const TrackState& contact, const std::string& seen_by) {
    if (seen_by.empty()) return {};
    std::string text = "Seen by " + seen_by;
    if (!contact.report_link) return text + (contact.unshared ? ", not reported" : "");
    text += std::string(", reported ") + by(contact.report_link) + " " + span(contact.report_age_sec) + " ago";
    return text + (contact.unshared ? ", not to everybody" : "");
}

// Lines on the map: Selected draws those of drones and guided weapons of the unit selected, All draws every one.
enum class Lines { Off, Selected, All };
inline bool drawn(Lines lines, const TrackState& t, uint64_t selected, uint64_t controlled) {
    if (!t.linked_to || lines == Lines::Off) return false;
    if (lines == Lines::All) return true;
    return t.link_line == LinkLine::Control || t.link_line == LinkLine::Broken
        ? t.id == selected || t.linked_to == selected || t.id == controlled || t.linked_to == controlled : false;
}
inline bool marked_cut_off(const TrackState& own) { return !own.is_missile && (own.unmanned_control == 4 || (!own.unmanned_control && (own.radio == RadioState::CutOff || own.radio == RadioState::Jammed))); }

} // namespace link_presentation
