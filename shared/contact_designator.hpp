#pragma once

#include <nlohmann/json.hpp>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <filesystem>

class ContactDesignationCatalog {
public:
    bool load(const std::filesystem::path& path, std::string& error) {
        try {
            std::ifstream input(path);
            if (!input) throw std::runtime_error("cannot open contact designator catalog: " + path.string());
            nlohmann::json root;
            input >> root;
            if (!root.is_object()) throw std::runtime_error("contact designator catalog root must be an object");
            if (root.value("schema_version", std::string{}) != "1.0")
                throw std::runtime_error("unsupported contact designator schema_version");
            const auto numbering = root.at("numbering");
            if (numbering.value("scope", std::string{}) != "observer_side")
                throw std::runtime_error("contact designator numbering.scope must be observer_side");
            const auto progression = root.at("progression");
            const auto early = progression.at("stages_1_through_3");
            const auto identified = progression.at("stages_4_and_5");
            if (early.value("retain_initial_designator", false) != true ||
                early.value("display", std::string{}) != "contact_designator")
                throw std::runtime_error("stages 1-3 must retain the contact designator");
            if (identified.value("require_positive_identification", false) != true ||
                identified.value("display", std::string{}) != "identified_platform_name")
                throw std::runtime_error("stages 4-5 must require positive platform identification");
            const auto types = root.at("contact_types");
            if (!types.is_object() || types.empty())
                throw std::runtime_error("contact_types must be a non-empty object");
            std::map<std::string, std::string> parsed;
            for (auto it = types.begin(); it != types.end(); ++it) {
                if (!it.value().is_object() || !it.value().contains("designator") ||
                    !it.value()["designator"].is_string())
                    throw std::runtime_error("contact type '" + it.key() + "' has no string designator");
                const std::string word = it.value()["designator"].get<std::string>();
                if (word.empty() || word.size() > 16)
                    throw std::runtime_error("contact type '" + it.key() + "' has an invalid designator length");
                for (unsigned char c : word)
                    if (c < 'A' || c > 'Z')
                        throw std::runtime_error("designators must contain uppercase A-Z characters only: " + word);
                parsed.emplace(it.key(), word);
            }
            static const char* required[] = {
                "surface", "air", "subsurface", "hostile_anti_ship_missile",
                "unknown_missile", "torpedo", "land", "emitter", "unknown"
            };
            for (const char* key : required)
                if (parsed.find(key) == parsed.end())
                    throw std::runtime_error("contact designator catalog is missing required contact type: " + std::string(key));
            designators_.swap(parsed);
            error.clear();
            return true;
        } catch (const std::exception& ex) {
            error = ex.what();
            return false;
        }
    }

    bool contains(const std::string& contact_type) const {
        return designators_.find(contact_type) != designators_.end();
    }

    std::string format(const std::string& contact_type, uint32_t track_number) const {
        auto it = designators_.find(contact_type);
        const std::string& word = it == designators_.end() ? fallback_designator() : it->second;
        std::ostringstream out;
        out << word << '-' << std::setw(3) << std::setfill('0')
            << (track_number == 0 ? 1 : track_number);
        return out.str();
    }

private:
    static const std::string& fallback_designator() {
        static const std::string value = "CONTACT";
        return value;
    }
    std::map<std::string, std::string> designators_;
};
