// GR-077: which sound and which picture.
#include "MediaCues.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

int main() {
    using namespace media;
    MapEffect e;
    e.size = 2; CHECK(gun_cue(e) == Cue::GunHeavy && fall_cue(e) == Cue::ShellSplash);
    e.size = 0; e.hit = 1; CHECK(gun_cue(e) == Cue::GunLight && fall_cue(e) == Cue::ShellHit);

    CHECK(event_cue("[T+0012.0s] DAMAGE: [BLUE] Iowa: rudder jammed") == Cue::Explosion);
    CHECK(event_cue("[T+0012.0s] IMPACT: [BLUE] Iowa: gunfire \xE2\x80\x94 SHIP SUNK!") == Cue::Sinking);
    CHECK(!event_cue("[T+0012.0s] DAMAGE CONTROL: [BLUE] Iowa: power restored"));
    CHECK(!event_cue("[T+0012.0s] WEAPON IMPACT: [BLUE] Missile struck SURFACE 1"));
    CHECK(!event_cue("[T+0012.0s] DAMAGE: [BLUE] Iowa: ran aground, about 5 min to float free"));
    CHECK(!event_cue("[T+"));

    SnapshotPacket picture{};
    picture.track_count = 1;
    auto& ship = picture.tracks[0];
    ship.id = 1; ship.solution = ContactSolution::Exact; ship.max_dp = 100; ship.dp = 100;
    HullWatch watch;
    CHECK(!watch.update(picture));
    ship.dp = 90; CHECK(!watch.update(picture));
    ship.dp = 60; CHECK(watch.update(picture));

    SnapshotPacket flight{};
    flight.track_count = 1;
    auto& weapon = flight.tracks[0];
    weapon.id = 5; weapon.solution = ContactSolution::Exact; weapon.is_missile = 1; weapon.platform_domain = PlatformDomain::Air;
    LaunchWatch launches;
    CHECK(launches.update(flight).empty()); // Already flying when we joined.
    CHECK(launches.update(flight).empty());
    weapon.id = 6; CHECK(launches.update(flight) == std::set<Cue>{Cue::MissileLaunch});
    std::snprintf(weapon.label, sizeof(weapon.label), "RGM-84D Harpoon IC");
    weapon.id = 9; CHECK(launches.update(flight) == std::set<Cue>{Cue::LaunchHarpoon});
    weapon.id = 7; weapon.platform_domain = PlatformDomain::Subsurface; CHECK(launches.update(flight).empty());
    weapon.id = 8; weapon.platform_domain = PlatformDomain::Air; weapon.solution = ContactSolution::RadarTrack; CHECK(launches.update(flight).empty());
    launches.clear(); weapon.solution = ContactSolution::Exact; CHECK(launches.update(flight).empty());

    CHECK(launch_cue("RIM-66M-2 SM-2MR Blk IIIA") == Cue::LaunchStandard);
    CHECK(launch_cue("BGM-109 Tomahawk") == Cue::LaunchTomahawk);
    CHECK(launch_cue("RIM-7M Sea Sparrow") == Cue::MissileLaunch);
    CHECK(event_cue("[T+0012.0s] POINT DEFENSE: Iowa destroyed a missile with 20mm/85 Mk15 Phalanx Blk 0 CIWS") == Cue::Ciws);
    CHECK(!event_cue("[T+0012.0s] POINT DEFENSE: Iowa destroyed a missile with 5in/38 Mk12"));

    const auto folder = std::filesystem::temp_directory_path() / "harpoon_media_test";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder / "cmo");
    for (const char* name : {"cmo/Ship_123.jpg", "cmo/Ship_123.txt", "cmo/Aircraft_123.png", "cmo/Aircraft_10.png", "Weapon_123.jpg", "Kongo.jpg", "odd name.jpg"})
        std::ofstream(folder / name) << "x";
    std::ofstream(folder / "index.csv") << "999000194,odd name.jpg\r\nWeapon_8,odd name.jpg\r\n";
    std::filesystem::create_directories(folder / "CWDB");
    for (const char* name : {"CWDB/Ship_123.txt", "CWDB/Ship_9.jpg", "Ship_7.webp"}) std::ofstream(folder / name) << "x";
    PictureLibrary library;
    library.load(folder);
    const auto ship123 = library.find(123, PlatformDomain::Surface, "Belknap");
    CHECK(ship123 && ship123->picture.filename() == "Ship_123.jpg" && ship123->description.filename() == "Ship_123.txt");
    CHECK(library.find(123, PlatformDomain::Air, "")->picture.filename() == "Aircraft_123.png");
    CHECK(library.find(999000111, PlatformDomain::Surface, "KONGO")->picture.filename() == "Kongo.jpg");
    CHECK(library.find(999000194, PlatformDomain::Surface, "Atlanta")->picture.filename() == "odd name.jpg");
    CHECK(library.find(7, PlatformDomain::Surface, "")->picture.filename() == "Ship_7.webp");
    CHECK(!library.find(9, PlatformDomain::Surface, ""));
    CHECK(ship123->description.parent_path().filename() == "cmo");
    CHECK(library.find(123, PlatformDomain::Air, "", true)->picture.filename() == "Weapon_123.jpg"); // Not the aircraft with that number.
    {   // The game's own pictures, and the player's before them.
        const auto place = fs::temp_directory_path() / "harpoon_picture_layers";
        fs::remove_all(place);
        for (const char* name : {"game", "player"}) fs::create_directories(place / name);
        for (const char* name : {"game/Ship_1.jpg", "game/Ship_2.jpg", "player/Ship_2.png", "player/mine.png"}) std::ofstream(place / name) << "x";
        std::ofstream(place / "game/index.csv") << "Ship_3,Ship_1.jpg\nShip_4,Ship_1.jpg\n";
        std::ofstream(place / "player/index.csv") << "Ship_4,mine.png\nShip_1,gone.png\n";
        media::PictureLibrary both;
        both.load(place / "player", place / "game");
        const auto of = [&](uint32_t id) { return both.find(id, PlatformDomain::Surface, "").value_or(media::Entry{}); };
        CHECK(of(1).game && of(1).picture.filename() == "Ship_1.jpg"); // The player's file is gone.
        CHECK(!of(2).game && of(2).picture.filename() == "Ship_2.png");
        CHECK(of(3).game && !of(4).game && of(4).picture.filename() == "mine.png" && of(5).picture.empty());
        fs::remove_all(place);
    }
    {   // Every picture of the game has a credit, and every line of the index a picture.
        const auto images = fs::path(HARPOON_SOURCE_DIR) / "database/images";
        std::set<std::string> credited, there;
        std::ifstream credits(images / "CREDITS.csv"), index(images / "index.csv");
        std::string line;
        std::getline(credits, line);
        while (std::getline(credits, line)) credited.insert(line.substr(0, line.find(',')));
        for (const auto& file : fs::directory_iterator(images)) if (media::is_picture(file.path())) there.insert(file.path().filename().string());
        CHECK(!there.empty() && credited == there);
        while (std::getline(index, line)) CHECK(there.contains(media::trimmed(line.substr(line.find(',') + 1))));
    }
    {   // Paths: inside the folder, outside it, and gone. Other lines and other kinds stay.
        const auto place = fs::temp_directory_path() / "harpoon_picture_links";
        fs::remove_all(place);
        fs::create_directories(place / "images/sub");
        std::ofstream(place / "images/sub/a.png") << "x";
        std::ofstream(place / "else, where.png") << "x";
        std::ofstream(place / "images/index.csv") << "Kongo,a.png\r\n999000001,a.png\r\nWeapon_5,a.png\r\n";
        using Library = media::PictureLibrary;
        const auto images = place / "images";
        const auto of = [&](uint32_t id, bool weapon) { Library now; now.load(images); const auto e = now.find(id, PlatformDomain::Surface, "", weapon); return e ? e->picture.filename().string() : std::string{}; };
        CHECK(of(5, true) == "a.png" && of(5, false).empty() && of(999000001, false) == "a.png");
        CHECK(Library::link(images, "Ship", 5, place / "else, where.png").empty() && of(5, false) == "else, where.png" && of(5, true) == "a.png");
        CHECK(Library::link(images, "Ship", 999000001, place / "else, where.png").empty() && of(999000001, false) == "else, where.png");
        CHECK(Library::link(images, "Ship", 5, images / "sub/a.png").empty() && of(5, false) == "a.png");
        std::ifstream file(images / "index.csv");
        const std::string text((std::istreambuf_iterator<char>(file)), {});
        CHECK(text.find("Ship_5,sub/a.png\n") != std::string::npos && text.find("Kongo,a.png") != std::string::npos && text.find("\n999000001,") == std::string::npos);
        file.close();
        CHECK(Library::linked(images, "Ship", 5) && Library::link(images, "Ship", 5, {}).empty() && !Library::linked(images, "Ship", 5) && of(5, false).empty() && of(5, true) == "a.png");
        fs::remove_all(place);
    }
    CHECK(!library.find(10, PlatformDomain::Air, "", true));
    CHECK(library.find(8, PlatformDomain::Air, "", true)->picture.filename() == "odd name.jpg" && !library.find(8, PlatformDomain::Air, ""));
    CHECK(!library.find(0, PlatformDomain::Surface, "Kongo")); // Not identified: nothing.
    CHECK(!library.find(5, PlatformDomain::Surface, ""));
    library.load(folder / "missing");
    CHECK(library.size() == 0);
    std::filesystem::remove_all(folder);
    return 0;
}
