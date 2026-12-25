#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

// Places map labels so that they do not cover each other or the unit symbols.
// Presentation only and free of Qt, so it can be tested without a display.
struct LabelBox {
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
};

inline double label_overlap(const LabelBox& a, const LabelBox& b) {
    const double w = std::min(a.x + a.w, b.x + b.w) - std::max(a.x, b.x);
    const double h = std::min(a.y + a.h, b.y + b.h) - std::max(a.y, b.y);
    return w > 0.0 && h > 0.0 ? w * h : 0.0;
}

struct LabelRequest {
    uint64_t id = 0;
    double x = 0.0, y = 0.0;   // Symbol centre.
    double radius = 0.0;       // Symbol radius to keep clear of.
    double w = 0.0, h = 0.0;   // Text size.
    int priority = 0;          // Higher values choose their place first.
};

struct PlacedLabel {
    size_t request = 0;        // Index into the request list.
    LabelBox box;
    bool leader = false;       // Far enough from its symbol to need a line.
};

class LabelLayout {
public:
    std::vector<PlacedLabel> place(const std::vector<LabelRequest>& requests,
                                   const std::vector<LabelBox>& obstacles, const LabelBox& view) {
        std::vector<LabelBox> taken = obstacles;
        for (const auto& r : requests)
            taken.push_back({r.x - r.radius, r.y - r.radius, 2 * r.radius, 2 * r.radius});
        std::vector<size_t> order(requests.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            return requests[a].priority != requests[b].priority
                ? requests[a].priority > requests[b].priority : requests[a].id < requests[b].id;
        });
        // A very busy picture searches only the nearest places.
        const int slotLimit = requests.size() > 150 ? Directions : SlotCount;

        std::vector<PlacedLabel> result;
        std::unordered_map<uint64_t, int> next;
        for (const size_t index : order) {
            const LabelRequest& r = requests[index];
            // Keep the previous place while it is free, so labels do not jump.
            // Move closer only when the nearer place has room to spare.
            const auto old = chosen_.find(r.id);
            const int previous = old != chosen_.end() && old->second < slotLimit ? old->second : -1;
            int best = -1;
            double lowest = 0.0;
            if (previous >= 0 && cost(slot(r, previous), taken, view, 1.0) == 0.0) {
                best = previous;
                for (int s = 0; s < previous / Directions * Directions; ++s)
                    if (cost(grown(slot(r, s), 6.0), taken, view, 1.0) == 0.0) { best = s; break; }
            }
            for (int s = 0; best < 0 && s < slotLimit; ++s)
                if (cost(slot(r, s), taken, view, 1.0) == 0.0) best = s;
            if (best < 0) { // Nothing is free: cover as little as possible.
                for (int s = 0; s < slotLimit; ++s) {
                    const double c = cost(slot(r, s), taken, view, best < 0 ? 0.0 : lowest);
                    if (best < 0 || c < lowest) { best = s; lowest = c; }
                }
            }
            const LabelBox box = slot(r, best);
            taken.push_back(box);
            next[r.id] = best;
            result.push_back({index, box, best >= Directions});
        }
        chosen_ = std::move(next);
        return result;
    }

private:
    static constexpr int Directions = 8;
    static constexpr std::array<double, 4> Gaps{4.0, 18.0, 36.0, 60.0};
    static constexpr int SlotCount = Directions * static_cast<int>(Gaps.size());

    static LabelBox grown(const LabelBox& b, double by) {
        return {b.x - by, b.y - by, b.w + 2 * by, b.h + 2 * by};
    }

    static LabelBox slot(const LabelRequest& r, int index) {
        const double d = r.radius + Gaps[static_cast<size_t>(index / Directions)];
        const double diagonal = d * 0.75;
        switch (index % Directions) {
            case 0: return {r.x + d, r.y - r.h / 2, r.w, r.h};
            case 1: return {r.x - d - r.w, r.y - r.h / 2, r.w, r.h};
            case 2: return {r.x + diagonal, r.y - diagonal - r.h, r.w, r.h};
            case 3: return {r.x + diagonal, r.y + diagonal, r.w, r.h};
            case 4: return {r.x - diagonal - r.w, r.y - diagonal - r.h, r.w, r.h};
            case 5: return {r.x - diagonal - r.w, r.y + diagonal, r.w, r.h};
            case 6: return {r.x - r.w / 2, r.y - d - r.h, r.w, r.h};
            default: return {r.x - r.w / 2, r.y + d, r.w, r.h};
        }
    }

    // Covered area. Stops early once a positive limit is reached.
    static double cost(const LabelBox& box, const std::vector<LabelBox>& taken, const LabelBox& view, double limit) {
        double total = std::max(0.0, box.w * box.h - label_overlap(box, view)) * 2.0;
        if (total < 0.01) total = 0.0; // Rounding only.
        for (const auto& other : taken) {
            if (limit > 0.0 && total >= limit) break;
            total += label_overlap(box, other);
        }
        return total;
    }

    std::unordered_map<uint64_t, int> chosen_;
};
