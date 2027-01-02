#pragma once
#include <nlohmann/json.hpp>
// A typed editor validates a complete document first. Return only changed
// leaves, retaining explicit null values (unlike JSON merge_patch).
inline nlohmann::json settings_changes(const nlohmann::json& old, const nlohmann::json& now) {
    auto result = nlohmann::json::object();
    for (const auto& [key,value] : now.items())
        if (!old.contains(key) || old[key] != value) {
            if (old.contains(key) && old[key].is_object() && value.is_object())
                result[key] = settings_changes(old[key],value);
            else result[key] = value;
        }
    return result;
}
