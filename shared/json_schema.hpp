#pragma once

#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <regex>
#include <string>
#include <vector>

// Checks a record against the part of JSON Schema that database/schemas uses.
// The messages are for people. A test fails when a schema uses a keyword that
// is not known here, so that no rule is skipped unnoticed.
namespace json_schema {
using Json = nlohmann::ordered_json; // Keeps the order of the fields in a file.
using Pointer = Json::json_pointer;

struct Problem {
    Pointer where;
    std::string what;
};

inline constexpr std::array KEYWORDS{"$schema", "$defs", "$ref", "title", "description", "type", "enum", "const", "properties", "required",
    "additionalProperties", "propertyNames", "items", "minItems", "maxItems", "uniqueItems", "minimum", "maximum", "exclusiveMinimum", "exclusiveMaximum",
    "minLength", "pattern", "format", "allOf", "anyOf", "not", "if", "then"};

inline std::string words(const Json& value) { return value.is_string() ? value.get<std::string>() : value.dump(-1, ' ', false, Json::error_handler_t::replace); }

inline bool has_type(const Json& value, const std::string& type) {
    if (type == "object") return value.is_object();
    if (type == "array") return value.is_array();
    if (type == "string") return value.is_string();
    if (type == "boolean") return value.is_boolean();
    if (type == "null") return value.is_null();
    if (type == "number") return value.is_number();
    if (type == "integer") return value.is_number_integer() || (value.is_number_float() && std::isfinite(value.get<double>()) && std::floor(value.get<double>()) == value.get<double>());
    return false;
}

// "type" is one name or a list of them. Without one, everything is allowed.
inline std::vector<std::string> types(const Json& schema) {
    if (!schema.is_object() || !schema.contains("type")) return {};
    const auto& type = schema["type"];
    if (type.is_string()) return {type.get<std::string>()};
    return type.get<std::vector<std::string>>();
}
inline bool allows(const Json& schema, const char* type) {
    if (schema.is_object() && schema.contains("enum")) return std::any_of(schema["enum"].begin(), schema["enum"].end(), [&](const Json& v) { return has_type(v, type); });
    const auto list = types(schema);
    return list.empty() || std::find(list.begin(), list.end(), type) != list.end();
}

inline const char* type_words(const std::string& type) {
    return type == "integer" ? "a whole number" : type == "number" ? "a number" : type == "boolean" ? "true or false" : type == "string" ? "text"
        : type == "array" ? "a list" : type == "object" ? "a group of fields" : "empty";
}

class Schema {
public:
    Schema() = default;
    explicit Schema(Json root) : root_(std::move(root)) {}
    const Json& root() const { return root_; }

    // The rules behind "$ref".
    const Json& resolve(const Json& schema) const {
        const Json* at = &schema;
        for (int depth = 0; depth < 8 && at->is_object() && at->contains("$ref"); ++depth)
            at = &root_.at(Pointer((*at)["$ref"].get<std::string>().substr(1)));
        return *at;
    }

    std::vector<Problem> check(const Json& value) const {
        std::vector<Problem> found;
        check(root_, value, Pointer(), found);
        return found;
    }
    // One field against its own rules.
    std::vector<Problem> check(const Json& schema, const Json& value) const {
        std::vector<Problem> found;
        check(schema, value, Pointer(), found);
        return found;
    }

private:
    bool passes(const Json& schema, const Json& value) const {
        std::vector<Problem> found;
        check(schema, value, Pointer(), found);
        return found.empty();
    }

    void check(const Json& s, const Json& value, const Pointer& at, std::vector<Problem>& found) const {
        if (s.is_boolean()) { if (!s.get<bool>()) found.push_back({at, "is not allowed"}); return; }
        const auto report = [&](std::string what) { found.push_back({at, std::move(what)}); };
        if (s.contains("$ref")) check(root_.at(Pointer(s["$ref"].get<std::string>().substr(1))), value, at, found);

        const auto wanted = types(s);
        if (!wanted.empty() && std::none_of(wanted.begin(), wanted.end(), [&](const auto& type) { return has_type(value, type); })) {
            std::string text;
            for (const auto& type : wanted) if (type != "null") text += (text.empty() ? "" : " or ") + std::string(type_words(type));
            report(value.is_null() ? "needs a value (" + text + ")" : "must be " + text);
            return;
        }
        if (s.contains("enum") && std::find(s["enum"].begin(), s["enum"].end(), value) == s["enum"].end()) {
            std::string text;
            for (const auto& choice : s["enum"]) if (!choice.is_null()) text += (text.empty() ? "" : ", ") + words(choice);
            report((value.is_null() ? "needs one of: " : "must be one of: ") + text);
        }
        if (s.contains("const") && value != s["const"]) report(s["const"].is_null() ? "must be empty" : "must be " + words(s["const"]));

        if (value.is_number()) {
            const double number = value.get<double>();
            const auto limit = [&](const char* key, bool bad, const char* text) { if (bad) report(std::string(text) + " " + words(s[key])); };
            if (s.contains("minimum")) limit("minimum", number < s["minimum"].get<double>(), "must be at least");
            if (s.contains("maximum")) limit("maximum", number > s["maximum"].get<double>(), "must be at most");
            if (s.contains("exclusiveMinimum")) limit("exclusiveMinimum", number <= s["exclusiveMinimum"].get<double>(), "must be more than");
            if (s.contains("exclusiveMaximum")) limit("exclusiveMaximum", number >= s["exclusiveMaximum"].get<double>(), "must be less than");
        } else if (value.is_string()) {
            const auto& text = value.get_ref<const std::string&>();
            if (s.contains("minLength")) {
                const auto letters = std::count_if(text.begin(), text.end(), [](unsigned char c) { return (c & 0xC0) != 0x80; });
                if (letters < s["minLength"].get<int>()) report("must not be empty");
            }
            if (s.contains("pattern") && !std::regex_search(text, std::regex(s["pattern"].get<std::string>()))) report("is not written the right way (" + words(s["pattern"]) + ")");
            if (s.value("format", std::string{}) == "uri" && !std::regex_match(text, std::regex("[A-Za-z][A-Za-z0-9+.-]*:[^\\s]+"))) report("must be a web address");
        } else if (value.is_array()) {
            if (s.contains("minItems") && value.size() < s["minItems"].get<size_t>()) report("needs at least " + words(s["minItems"]) + " in the list");
            if (s.contains("maxItems") && value.size() > s["maxItems"].get<size_t>()) report("takes at most " + words(s["maxItems"]) + " in the list");
            if (s.value("uniqueItems", false))
                for (size_t i = 1; i < value.size(); ++i)
                    if (std::find(value.begin(), value.begin() + static_cast<std::ptrdiff_t>(i), value[i]) != value.begin() + static_cast<std::ptrdiff_t>(i)) { report("lists " + words(value[i]) + " twice"); break; }
            if (s.contains("items")) for (size_t i = 0; i < value.size(); ++i) check(s["items"], value[i], at / i, found);
        } else if (value.is_object()) {
            if (s.contains("required"))
                for (const auto& key : s["required"])
                    if (!value.contains(key.get<std::string>())) found.push_back({at / key.get<std::string>(), "is required"});
            for (const auto& [key, part] : value.items()) {
                if (s.contains("properties") && s["properties"].contains(key)) check(s["properties"][key], part, at / key, found);
                else if (s.contains("additionalProperties")) {
                    const auto& other = s["additionalProperties"];
                    if (other.is_boolean() && !other.get<bool>()) found.push_back({at / key, "is not a field of this kind of record"});
                    else if (other.is_object()) check(other, part, at / key, found);
                }
                if (s.contains("propertyNames") && !passes(s["propertyNames"], Json(key))) found.push_back({at / key, "is not a field that belongs here"});
            }
        }

        if (s.contains("allOf")) for (const auto& part : s["allOf"]) check(part, value, at, found);
        if (s.contains("anyOf") && std::none_of(s["anyOf"].begin(), s["anyOf"].end(), [&](const Json& part) { return passes(part, value); })) {
            std::string text;
            for (const auto& part : s["anyOf"]) if (part.contains("required")) for (const auto& key : part["required"]) text += (text.empty() ? "" : " or ") + words(key);
            report(text.empty() ? "does not fit any of the allowed forms" : "needs " + text);
        }
        if (s.contains("not") && passes(s["not"], value)) report("must not be " + words(value));
        if (s.contains("if") && s.contains("then") && passes(s["if"], value)) check(s["then"], value, at, found);
    }

    Json root_ = Json::object();
};

} // namespace json_schema
