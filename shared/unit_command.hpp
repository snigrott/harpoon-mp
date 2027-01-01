#pragma once

#include "protocol.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// GR-101: who of a side commands which unit. A unit belongs to the player who last gave it an
// order. A teammate who wants it asks; who does not answer in time gives it up. The
// simulation knows nothing of this: the server asks here before it passes an order on.
class UnitCommand {
public:
    struct Ask { uint32_t id = 0; Side side = Side::Neutral; std::string from, owner; std::vector<uint32_t> units; double until = 0.0; };
    enum class What { Taken, Given, Refused, Released };
    struct News { What what; Side side; std::string by, from; std::vector<uint32_t> units; }; // by has them now, or was refused; from had them.
    using Here = std::function<bool(Side, const std::string&)>; // Whether this player is connected.

    static constexpr double ASK_AGAIN_SEC = 30.0; // After a refusal.

    explicit UnitCommand(double wait_sec = 20.0) : wait_(wait_sec) {}

    // The unit an order is for, if it is one that belongs to somebody. What a side thinks of a
    // contact and orders for a whole side or mission are everybody's; so are torpedoes under way.
    static uint32_t unit_of(const CommandPacket& order) {
        const bool shared = order.set_contact_affiliation || order.mark_mines || order.ask_identity || order.torpedo_id || order.doctrine_scope == DoctrineScope::Side || order.doctrine_scope == DoctrineScope::Mission;
        return shared ? 0 : order.controlled_id;
    }
    static uint32_t unit_of(const RoutePacket& order) { return order.controlled_id; }
    static uint32_t unit_of(const StrategyPacket& order) { return order.order == MissionOrder::Assign ? order.unit : 0; }

    // True: the order may be carried out, and the unit is this player's from now on.
    // False: it is somebody else's, who has been asked.
    bool order(Side side, const std::string& by, uint32_t unit, double now, const Here& here) {
        if (!unit) return true;
        const auto owner = owners_.find(unit);
        if (owner != owners_.end() && owner->second.side == side && owner->second.name != by && here(side, owner->second.name)) {
            ask(side, by, unit, now, here);
            return false;
        }
        if (owner == owners_.end() || owner->second.name != by) { owners_[unit] = {side, by}; ++revision_; }
        return true;
    }

    // For a unit nobody here has, it is given at once.
    void ask(Side side, const std::string& by, uint32_t unit, double now, const Here& here) {
        if (!unit) return;
        const auto found = owners_.find(unit);
        if (found == owners_.end() || found->second.side != side || !here(side, found->second.name)) { owners_[unit] = {side, by}; ++revision_; return; }
        const std::string owner = found->second.name;
        if (owner == by) return;
        if (const auto no = refused_.find({by, unit}); no != refused_.end() && now < no->second) return;
        if (wait_ <= 0.0) { hand_over({0, side, by, owner, {unit}, now}, What::Taken); return; }
        for (auto& open : asks_) // Orders for a group come one by one: one question for all.
            if (open.side == side && open.from == by && open.owner == owner) {
                if (std::find(open.units.begin(), open.units.end(), unit) == open.units.end()) { open.units.push_back(unit); ++revision_; }
                return;
            }
        asks_.push_back({++last_ask_, side, by, owner, {unit}, now + wait_});
        ++revision_;
    }

    void answer(Side side, const std::string& by, uint32_t ask, bool yes, double now) {
        const auto open = std::find_if(asks_.begin(), asks_.end(), [&](const Ask& a) { return a.id == ask && a.side == side && a.owner == by; });
        if (open == asks_.end()) return;
        const Ask it = *open;
        asks_.erase(open);
        ++revision_;
        if (yes) return hand_over(it, What::Taken);
        for (const uint32_t unit : it.units) refused_[{it.from, unit}] = now + ASK_AGAIN_SEC;
        news_.push_back({What::Refused, side, it.from, by, it.units});
    }

    void release(Side side, const std::string& by, uint32_t unit) {
        if (owner(side, unit) != by) return;
        forget(unit);
        news_.push_back({What::Released, side, {}, by, {unit}});
    }

    // To another player, by who has it; a unit nobody has can be given by anybody.
    void give(Side side, const std::string& by, uint32_t unit, const std::string& to, const Here& here) {
        const std::string has = owner(side, unit);
        if (!unit || !here(side, to) || to == has || (!has.empty() && has != by && here(side, has))) return;
        forget(unit);
        owners_[unit] = {side, to};
        news_.push_back({What::Given, side, to, by, {unit}});
    }

    // Time is up, or one of the two has left.
    void update(double now, const Here& here) {
        for (size_t i = 0; i < asks_.size();) {
            const Ask it = asks_[i];
            const bool gone = !here(it.side, it.from), alone = !here(it.side, it.owner);
            if (!gone && !alone && now < it.until) { ++i; continue; }
            asks_.erase(asks_.begin() + static_cast<std::ptrdiff_t>(i));
            ++revision_;
            if (!gone) hand_over(it, What::Taken);
        }
    }

    void rename(Side side, const std::string& before, const std::string& after) {
        for (auto& [unit, owner] : owners_) if (owner.side == side && owner.name == before) owner.name = after;
        for (auto& open : asks_) if (open.side == side) for (auto* name : {&open.from, &open.owner}) if (*name == before) *name = after;
        ++revision_;
    }
    void clear() { owners_.clear(); asks_.clear(); refused_.clear(); news_.clear(); ++revision_; }

    std::string owner(Side side, uint32_t unit) const {
        const auto found = owners_.find(unit);
        return found == owners_.end() || found->second.side != side ? std::string{} : found->second.name;
    }
    const std::vector<Ask>& asks() const { return asks_; }
    std::vector<News> take_news() { return std::exchange(news_, {}); }
    uint64_t revision() const { return revision_; } // Changes with everything a player should see.

    // What players of one side are told: never the other side's.
    nlohmann::json picture(Side side, double now) const {
        auto units = nlohmann::json::array(), open = nlohmann::json::array();
        for (const auto& [unit, owner] : owners_) if (owner.side == side) units.push_back({unit, owner.name});
        for (const auto& a : asks_) if (a.side == side) open.push_back({{"id", a.id}, {"from", a.from}, {"owner", a.owner}, {"units", a.units}, {"left", std::max(0.0, a.until - now)}});
        auto refused = nlohmann::json::array();
        for (const auto& [who, until] : refused_) if (until > now && !owner(side, who.second).empty()) refused.push_back({who.first, who.second, until - now});
        return {{"units", std::move(units)}, {"asks", std::move(open)}, {"refused", std::move(refused)}};
    }

    // For saved games. Open questions are not kept: who asked can ask again.
    nlohmann::json save() const {
        auto all = nlohmann::json::array();
        for (const auto& [unit, owner] : owners_) all.push_back({unit, static_cast<int>(owner.side), owner.name});
        return all;
    }
    void restore(const nlohmann::json& all) {
        clear();
        if (all.is_array()) for (const auto& one : all) {
            const int side = one.at(1);
            if (side >= 0 && side <= 2) owners_[one.at(0).get<uint32_t>()] = {static_cast<Side>(side), one.at(2).get<std::string>()};
        }
    }

private:
    struct Owner { Side side = Side::Neutral; std::string name; };

    void hand_over(const Ask& it, What what) {
        std::vector<uint32_t> units;
        for (const uint32_t unit : it.units) if (owner(it.side, unit) == it.owner) { owners_[unit] = {it.side, it.from}; units.push_back(unit); }
        ++revision_;
        if (!units.empty()) news_.push_back({what, it.side, it.from, it.owner, std::move(units)});
    }
    void forget(uint32_t unit) {
        owners_.erase(unit);
        for (auto& open : asks_) std::erase(open.units, unit);
        std::erase_if(asks_, [](const Ask& a) { return a.units.empty(); });
        ++revision_;
    }

    double wait_;
    std::map<uint32_t, Owner> owners_;
    std::vector<Ask> asks_;
    std::map<std::pair<std::string, uint32_t>, double> refused_;
    std::vector<News> news_;
    uint32_t last_ask_ = 0;
    uint64_t revision_ = 0;
};
