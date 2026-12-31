// GR-098: suggested names for groups.
#include "game_group_names.hpp"
#include <cstdio>
#include <cstdlib>
#include <set>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

int main() {
    namespace names = game_group_names;
    using names::Kind; using names::Task; using names::Tradition;
    std::string problem;
    const auto all = names::load(HARPOON_SOURCE_DIR, problem);
    CHECK(problem.empty());

    // Whose way: most units decide, otherwise the side.
    CHECK(names::tradition_of(all, {}, Side::Blue) == Tradition::Nato && names::tradition_of(all, {"", "Civilian / Generic"}, Side::Red) == Tradition::Soviet);
    CHECK(names::tradition_of(all, {}, Side::Neutral) == Tradition::Other);
    CHECK(names::tradition_of(all, {"China", "China", "Russia"}, Side::Red) == Tradition::Chinese);
    CHECK(names::tradition_of(all, {"United States"}, Side::Red) == Tradition::Nato && names::tradition_of(all, {"Soviet Union / Russia"}, Side::Blue) == Tradition::Soviet);
    CHECK(names::tradition_of(all, {"China", "Russia"}, Side::Red) == Tradition::Soviet); // As many of each.
    CHECK(names::tradition_of(all, {"Germany", "Germany"}, Side::Red) == Tradition::Nato && names::tradition_of(all, {"Germany", "Germany"}, Side::Red, 1941) == Tradition::Other);
    CHECK(names::tradition_of(all, {"Algeria"}, Side::Red) == Tradition::Other);

    // Whatever is asked: short, plain, the same for the same seed, and never one that is in use.
    for (size_t t = 0; t < 4; ++t) for (size_t k = 0; k < 4; ++k) for (size_t task = 0; task < 4; ++task) {
        names::Request request{static_cast<Tradition>(t), static_cast<Kind>(k), static_cast<Task>(task), "Shandong", {}, 1};
        std::set<std::string> seen;
        for (uint64_t seed = 0; seed < 80; ++seed) {
            request.seed = seed;
            const auto name = names::suggest(all, request);
            CHECK(!name.empty() && name.size() <= names::MAX_BYTES && name.find('{') == std::string::npos && name == names::suggest(all, request));
            CHECK(std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isalnum(c) || c == ' ' || c == '.'; }));
            CHECK(seen.insert(names::lower(name)).second);
            request.used.push_back(name);
        }
        // The same letters in another case are the same name.
        request.used = {names::lower(names::suggest(all, {request.tradition, request.kind, request.task, "", {}, 5}))};
        request.lead.clear(); request.seed = 5;
        CHECK(names::lower(names::suggest(all, request)) != request.used[0]);
    }
    // What the kind and the task make of it.
    const auto starts = [&](Tradition t, Kind k, Task task, const char* with) {
        for (uint64_t seed = 0; seed < 50; ++seed) if (!names::suggest(all, {t, k, task, "", {}, seed}).starts_with(with)) return false;
        return true;
    };
    CHECK(starts(Tradition::Soviet, Kind::Surface, Task::Any, "KUG ") && starts(Tradition::Soviet, Kind::Surface, Task::AntiSubmarine, "KPUG "));
    CHECK(starts(Tradition::Nato, Kind::Surface, Task::Strike, "SAG ") && starts(Tradition::Nato, Kind::Mixed, Task::Patrol, "TG "));
    // Without a leading ship none is named, and one that is too long is left out.
    bool led = false;
    for (uint64_t seed = 0; seed < 50; ++seed) {
        led |= names::suggest(all, {Tradition::Chinese, Kind::Surface, Task::Any, "Shandong", {}, seed}) == "Shandong Biandui";
        CHECK(!names::suggest(all, {Tradition::Chinese, Kind::Surface, Task::Any, "", {}, seed}).starts_with(" "));
        CHECK(names::suggest(all, {Tradition::Chinese, Kind::Surface, Task::Any, "A ship with a very long name", {}, seed}).size() <= names::MAX_BYTES);
    }
    CHECK(led);
    // A second group does not take the first one's word.
    for (uint64_t seed = 0; seed < 200; ++seed) CHECK(names::suggest(all, {Tradition::Soviet, Kind::Surface, Task::AntiSubmarine, "", {"KUG Granit"}, seed}) != "KPUG Granit");

    // A player's file that cannot be used is left out.
    const auto before = player_folder::elsewhere();
    const auto folder = std::filesystem::temp_directory_path() / "harpoon_group_names";
    std::filesystem::create_directories(folder);
    player_folder::elsewhere() = folder;
    { std::ofstream(folder / "group_names.json") << R"({"traditions": {"soviet": {"words": ["Taiga"]}}})"; }
    CHECK(names::suggest(names::load(HARPOON_SOURCE_DIR, problem), {Tradition::Soviet, Kind::Surface, Task::Any, "", {}, 1}) == "KUG Taiga" && problem.empty());
    { std::ofstream(folder / "group_names.json") << R"({"traditions": {"soviet": {"words": []}}})"; }
    CHECK(!names::load(HARPOON_SOURCE_DIR, problem).styles[1].words.empty() && !problem.empty());
    std::filesystem::remove_all(folder);
    player_folder::elsewhere() = before;

    for (size_t t = 0; t < 4; ++t) {
        std::printf("%s:", names::TRADITIONS[t]);
        int n = 0;
        for (const auto& [kind, task] : {std::pair{Kind::Surface, Task::Any}, {Kind::Surface, Task::AntiSubmarine}, {Kind::Submarine, Task::Any}, {Kind::Aircraft, Task::Any}, {Kind::Mixed, Task::Any}})
            std::printf(" %s;", names::suggest(all, {static_cast<Tradition>(t), kind, task, "", {}, static_cast<uint64_t>(++n)}).c_str());
        std::puts("");
    }
    std::puts("GR-098 group names: ok");
}
