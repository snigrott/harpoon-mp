#pragma once
// GR-071: the period a ship or aircraft record belongs to, so that it can be found by it.
#include <array>
#include <string>

namespace game_era {
struct Era { const char* name; int from, to; };
inline constexpr std::array ERAS{Era{"WWI", 1900, 1918}, Era{"Interwar", 1919, 1938}, Era{"WWII", 1939, 1945}, Era{"Cold War", 1946, 1991}, Era{"Modern", 1992, 2100}};

inline std::string of_year(int year) {
    for (const auto& era : ERAS) if (year >= era.from && year <= era.to) return era.name;
    return {};
}
// What the record says, or else what its year says. Empty when it says neither.
template<class Json>
std::string of(const Json& record) {
    if (!record.is_object()) return {};
    if (const auto era = record.find("era"); era != record.end() && era->is_string()) return era->template get<std::string>();
    const auto year = record.find("year");
    return year != record.end() && year->is_number_integer() ? of_year(year->template get<int>()) : std::string{};
}
// A record without a period is shown with every one.
inline bool shows(const std::string& wanted, const std::string& era) { return wanted.empty() || era.empty() || wanted == era; }
}
