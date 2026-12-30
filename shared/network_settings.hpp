#pragma once

#include "player_folder.hpp"
#include "protocol.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

// GR-101: config/network.json, with what player/network.json changes in it. Server and
// client read the same file, so both know the port.
struct NetworkSettings {
    static constexpr uint16_t USUAL_PORT = 28150; // Only for a client without the game's files.
    uint16_t port = 0;
    bool open_to_others = true, wait_in_lobby = false, observers_see_everything = false;
    std::string listen_on, public_address, public_address_server, host, join_address, player_name;
    size_t max_players = 0;
    double pictures_per_second = 0.0, takeover_seconds = 0.0;

    static std::filesystem::path own_file(const std::filesystem::path& root) { return player_folder::of(root) / "network.json"; }

    static NetworkSettings read(const nlohmann::json& from) {
        const auto number = [&](const char* key, double least, double most, bool whole = false) {
            const auto& value = from.at(key);
            const double n = value.is_number() ? value.get<double>() : std::nan("");
            if (!(n >= least && n <= most) || (whole && n != std::floor(n))) {
                char text[160];
                std::snprintf(text, sizeof(text), "%s must be a %snumber from %.0f to %.0f", key, whole ? "whole " : "", least, most);
                throw std::runtime_error(text);
            }
            return n;
        };
        const auto yes = [&](const char* key) { if (!from.at(key).is_boolean()) throw std::runtime_error(std::string(key) + " must be true or false"); return from.at(key).get<bool>(); };
        const auto text = [&](const char* key) { if (!from.at(key).is_string()) throw std::runtime_error(std::string(key) + " must be text in quotes"); return from.at(key).get<std::string>(); };
        NetworkSettings s;
        s.port = static_cast<uint16_t>(number("port", 1, 65535, true));
        s.open_to_others = yes("open_to_others");
        s.listen_on = text("listen_on");
        s.public_address = text("public_address");
        s.public_address_server = text("public_address_server");
        s.max_players = static_cast<size_t>(number("max_players", 1, static_cast<double>(MAX_CONNECTIONS), true));
        s.pictures_per_second = number("pictures_per_second", 1, 10);
        s.wait_in_lobby = yes("wait_in_lobby");
        s.host = text("host");
        s.takeover_seconds = number("takeover_seconds", 0, 600);
        s.observers_see_everything = yes("observers_see_everything");
        s.join_address = text("join_address");
        s.player_name = text("player_name");
        return s;
    }

    // A player's file that cannot be used is left out, and problem says why.
    static NetworkSettings load(const std::filesystem::path& root, std::string& problem) {
        problem.clear();
        const auto supplied = parse(root / "config" / "network.json");
        std::error_code error;
        if (const auto own = own_file(root); std::filesystem::exists(own, error)) {
            try {
                auto both = supplied;
                both.merge_patch(parse(own));
                return read(both);
            } catch (const std::exception& e) { problem = "player/network.json is not used: " + std::string(e.what()); }
        }
        return read(supplied);
    }

    // Puts these into the player's file and leaves the rest of it as it is. False when that
    // cannot be done, also when the file cannot be read: a mistake in it is not wiped out.
    static bool save(const std::filesystem::path& root, const nlohmann::json& changes) {
        const auto file = own_file(root);
        nlohmann::ordered_json all = nlohmann::ordered_json::object();
        std::error_code error;
        try {
            if (std::filesystem::exists(file, error)) { std::ifstream input(file); all = nlohmann::ordered_json::parse(input); }
            if (!all.is_object()) return false;
            const auto before = all;
            for (const auto& [key, value] : changes.items()) all[key] = value;
            if (all == before) return true;
            std::filesystem::create_directories(file.parent_path(), error);
            auto part = file;
            part += ".tmp";
            {
                std::ofstream output(part, std::ios::binary | std::ios::trunc);
                output << all.dump(2) << '\n';
                if (!output.flush()) return false;
            }
            std::filesystem::rename(part, file, error);
            return !error;
        } catch (const std::exception&) { return false; }
    }

    struct Address { std::string host; uint16_t port = 0; }; // No host: it is not an address.
    // "example.org" or "example.org:28151".
    static Address split(std::string text, uint16_t usual) {
        const auto blank = [](char c) { return c == ' ' || c == '\t'; };
        while (!text.empty() && blank(text.back())) text.pop_back();
        while (!text.empty() && blank(text.front())) text.erase(0, 1);
        const auto colon = text.rfind(':');
        if (colon == std::string::npos) return {text, usual};
        const auto digits = text.substr(colon + 1);
        if (digits.empty() || digits.size() > 5 || digits.find_first_not_of("0123456789") != std::string::npos) return {};
        const int port = std::stoi(digits);
        return port >= 1 && port <= 65535 ? Address{text.substr(0, colon), static_cast<uint16_t>(port)} : Address{};
    }

private:
    static nlohmann::json parse(const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        auto all = nlohmann::json::parse(input);
        if (!all.is_object()) throw std::runtime_error("it holds no settings");
        return all;
    }
};
