#include "chat.hpp"
#include "network_settings.hpp"
#include "picture_packing.hpp"
#include "public_address.hpp"
#include "unit_command.hpp"
#include <chrono>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <set>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace fs = std::filesystem;
using What = UnitCommand::What;

static void settings() {
    // player_folder::of() of a folder of our own, so that no player's file has a say.
    const fs::path root = fs::temp_directory_path() / ("harpoon_network_" + std::to_string(std::random_device{}()));
    fs::create_directories(root / "config");
    fs::copy_file(fs::path(HARPOON_SOURCE_DIR) / "config" / "network.json", root / "config" / "network.json");
#ifdef _WIN32
    _putenv_s("HARPOON_PLAYER_FOLDER", (root / "player").string().c_str());
#else
    setenv("HARPOON_PLAYER_FOLDER", (root / "player").c_str(), 1);
#endif
    std::string problem;
    const auto usual = NetworkSettings::load(root, problem);
    CHECK(problem.empty() && usual.port == NetworkSettings::USUAL_PORT && usual.takeover_seconds == 20.0 && usual.max_players == 16 && !usual.wait_in_lobby);
    const auto own = NetworkSettings::own_file(root);
    const auto put = [&](const char* text) { fs::create_directories(own.parent_path()); std::ofstream(own) << text; };
    put(R"({"port": 30000, "mine": 1})");
    CHECK(NetworkSettings::load(root, problem).port == 30000 && problem.empty());
    CHECK(NetworkSettings::save(root, {{"player_name", "Ann"}}));
    const auto after = NetworkSettings::load(root, problem);
    CHECK(after.port == 30000 && after.player_name == "Ann" && after.takeover_seconds == 20.0);
    { std::ifstream file(own); CHECK(nlohmann::json::parse(file).at("mine") == 1); } // What the player wrote stays.
    for (const char* bad : {R"({"port": 0})", R"({"port": 70000})", R"({"port": 30000.5})", R"({"port": "30000"})", R"({"max_players": 99})",
                            R"({"open_to_others": 1})", R"({"pictures_per_second": 0})", R"({"port": null})", "[1]", "{"}) {
        put(bad);
        CHECK(NetworkSettings::load(root, problem).port == NetworkSettings::USUAL_PORT && !problem.empty());
    }
    CHECK(!NetworkSettings::save(root, {{"player_name", "Ann"}})); // A file with a mistake is not written over.
    fs::remove_all(root);

    const auto is = [](const char* text, const char* host, int port) { const auto a = NetworkSettings::split(text, 28150); return a.host == host && a.port == port; };
    CHECK(is("example.org", "example.org", 28150) && is(" 10.0.0.5:28151 ", "10.0.0.5", 28151));
    for (const char* bad : {"host:", "host:0", "host:65536", "host:12x", "host:999999"}) CHECK(NetworkSettings::split(bad, 1).host.empty());
}

static void chat_text() {
    const auto line = chat::read("[T+12.0] " + chat::message("Ann", Side::Blue, false, "turn: now"));
    CHECK(line && line->from == "Ann" && line->text == "turn: now" && !line->to_all);
    const auto all = chat::read(chat::message("Ann", Side::Red, true, "hello"));
    CHECK(all && all->to_all && all->from == "Ann, RED" && all->text == "hello");
    CHECK(!chat::read("TURN: x") && !chat::read("CHAT nothing"));
    CHECK(chat::tidy("a\nb\x1b[31m\t") == "a b [31m" || chat::tidy("a\nb\x1b[31m\t").find('\x1b') == std::string::npos);
    CHECK(chat::tidy("[x] <b> & \"y\"") == "[x] <b> & \"y\"" && chat::tidy(" \n ").empty());
    CHECK(chat::tidy(std::string(1000, 'x')).size() == chat::MAX_BYTES);
    CHECK(chat::tidy("a\xE2\x80\xAE" "b").find("\xE2\x80\xAE") == std::string::npos); // Turns text round.
    // The longest name and text still fit.
    CHECK(chat::message(std::string(player_name::MAX_BYTES, 'n'), Side::Neutral, true, std::string(chat::MAX_BYTES, 'x')).size() + 20 < sizeof(SideEventPacket::text));
}

static void packing() {
    picture_packing::Packer packer;
    std::mt19937 random(7);
    std::vector<uint8_t> picture(200000);
    for (size_t i = 0; i < picture.size(); i += 1 + random() % 40) picture[i] = static_cast<uint8_t>(random());
    const auto packed = packer.pack(picture);
    CHECK(!packed.empty() && packed.size() < picture.size() / 4 && packed[0] == static_cast<uint8_t>(PacketType::PackedPicture));
    CHECK(packer.unpack(packed.data(), packed.size()) == picture);
    CHECK(packer.pack({}).empty());
    std::vector<uint8_t> noise(2000);
    for (auto& byte : noise) byte = static_cast<uint8_t>(random());
    CHECK(packer.pack(noise).empty()); // Would not get smaller.
    for (size_t size = 0; size < packed.size(); size += 1 + size / 3) CHECK(packer.unpack(packed.data(), size) != picture);
    for (int i = 0; i < 300; ++i) { // Whatever arrives, it must not crash.
        auto broken = packed;
        for (int n = 0; n < 4; ++n) broken[random() % (i % 2 ? broken.size() : 14)] = static_cast<uint8_t>(random());
        packer.unpack(broken.data(), broken.size());
    }
}

static void commanding() {
    std::set<std::string> players{"Ann", "Bob", "Cy"};
    const UnitCommand::Here here = [&](Side side, const std::string& name) { return side == Side::Blue && players.contains(name); };
    UnitCommand all(20.0);
    const Side blue = Side::Blue;
    CHECK(all.order(blue, "Ann", 1, 0, here) && all.order(blue, "Ann", 1, 0, here) && all.owner(blue, 1) == "Ann" && all.asks().empty());
    CHECK(all.order(blue, "Bob", 0, 0, here)); // For the whole side.

    // Without an answer the teammate gets it after 20 seconds, not before.
    CHECK(!all.order(blue, "Bob", 1, 100, here) && !all.order(blue, "Bob", 1, 101, here) && all.asks().size() == 1);
    CHECK(all.order(blue, "Ann", 2, 101, here) && !all.order(blue, "Bob", 2, 101, here) && all.asks().size() == 1 && all.asks()[0].units.size() == 2);
    CHECK(all.order(blue, "Ann", 1, 102, here)); // Until then it goes on taking orders from its commander.
    all.update(119.9, here);
    CHECK(all.owner(blue, 1) == "Ann" && all.take_news().empty());
    all.update(120.0, here);
    CHECK(all.owner(blue, 1) == "Bob" && all.owner(blue, 2) == "Bob" && all.asks().empty());
    auto news = all.take_news();
    CHECK(news.size() == 1 && news[0].what == What::Taken && news[0].by == "Bob" && news[0].from == "Ann" && news[0].units.size() == 2);

    // Refused: not again for a while. Only the one who was asked can answer.
    CHECK(!all.order(blue, "Ann", 1, 200, here));
    const uint32_t id = all.asks()[0].id;
    all.answer(blue, "Cy", id, true, 201); all.answer(Side::Red, "Bob", id, true, 201); all.answer(blue, "Ann", id, true, 201);
    CHECK(all.owner(blue, 1) == "Bob" && all.asks().size() == 1);
    all.answer(blue, "Bob", id, false, 201);
    CHECK(all.take_news()[0].what == What::Refused && !all.order(blue, "Ann", 1, 210, here) && all.asks().empty());
    CHECK(all.picture(blue, 210).at("refused").size() == 1);
    CHECK(!all.order(blue, "Ann", 1, 232, here) && all.asks().size() == 1);
    all.answer(blue, "Bob", all.asks()[0].id, true, 233);
    CHECK(all.owner(blue, 1) == "Ann");

    // Who has left keeps nothing; who asked and left gets nothing.
    CHECK(!all.order(blue, "Cy", 2, 300, here));
    players.erase("Bob");
    all.update(300.1, here);
    CHECK(all.owner(blue, 2) == "Cy");
    players.insert("Bob");
    CHECK(!all.order(blue, "Bob", 2, 301, here));
    players.erase("Bob");
    all.update(400, here);
    CHECK(all.owner(blue, 2) == "Cy" && all.asks().empty());
    players.insert("Bob");

    // Giving and letting go. Nobody else can do it.
    all.give(blue, "Bob", 2, "Bob", here); all.release(blue, "Bob", 2);
    CHECK(all.owner(blue, 2) == "Cy");
    all.give(blue, "Cy", 2, "Nobody", here);
    CHECK(all.owner(blue, 2) == "Cy");
    all.give(blue, "Cy", 2, "Bob", here);
    CHECK(all.owner(blue, 2) == "Bob");
    all.release(blue, "Bob", 2);
    CHECK(all.owner(blue, 2).empty() && all.order(blue, "Ann", 2, 401, here));

    // The other side is told nothing, and a saved game knows it again.
    CHECK(all.picture(Side::Red, 401).at("units").empty() && all.picture(blue, 401).at("units").size() == 2);
    UnitCommand again(20.0);
    again.restore(all.save());
    CHECK(again.owner(blue, 1) == "Ann" && again.owner(blue, 2) == "Ann");
    again.rename(blue, "Ann", "Annie");
    CHECK(again.owner(blue, 1) == "Annie");

    CommandPacket order{};
    order.controlled_id = 5;
    CHECK(UnitCommand::unit_of(order) == 5);
    order.set_contact_affiliation = 1;
    CHECK(UnitCommand::unit_of(order) == 0);
}

// Answers of a STUN server, RFC 8489.
static void addresses() {
    const auto asked = public_address::request();
    const auto answer = [&](std::vector<uint8_t> attributes) {
        std::vector<uint8_t> bytes{0x01, 0x01, 0x00, static_cast<uint8_t>(attributes.size())};
        bytes.insert(bytes.end(), asked.begin() + 4, asked.end());
        bytes.insert(bytes.end(), attributes.begin(), attributes.end());
        return bytes;
    };
    const auto read = [&](const std::vector<uint8_t>& bytes) { return public_address::read(asked, bytes.data(), bytes.size()).value_or(""); };
    // 203.0.113.5, hidden with the cookie 21 12 A4 42, behind another attribute that is padded.
    const std::vector<uint8_t> good{0x80, 0x22, 0, 3, 'a', 'b', 'c', 0, 0x00, 0x20, 0, 8, 0, 1, 0, 0, 203 ^ 0x21, 0 ^ 0x12, 113 ^ 0xA4, 5 ^ 0x42};
    CHECK(read(answer(good)) == "203.0.113.5");
    CHECK(read(answer({0x00, 0x01, 0, 8, 0, 1, 0, 0, 203, 0, 113, 5})) == "203.0.113.5");
    CHECK(read(answer({0x00, 0x20, 0, 20, 0, 2, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16})).empty()); // IPv6
    auto other = answer(good);
    other[12] ^= 1; // The answer to somebody else's question.
    CHECK(read(other).empty() && read({}).empty());
    for (size_t size = 0; size < answer(good).size(); ++size) { auto cut = answer(good); cut.resize(size); CHECK(read(cut).empty()); }
    CHECK(read(answer({0x00, 0x20, 0xFF, 0xFF, 0, 1, 0, 0})).empty());
}

// The computer behind an address or a name.
static void lookup() {
    CHECK(enet_initialize() == 0);
    const auto find = [](const std::string& name) {
        public_address::Lookup lookup;
        CHECK(!lookup.running() && !lookup.done());
        lookup.start(name);
        CHECK(lookup.running());
        for (int i = 0; i < 3000 && !lookup.done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        CHECK(lookup.done());
        const auto address = lookup.take();
        CHECK(!lookup.running());
        char text[64]{};
        return address && enet_address_get_host_ip(&*address, text, sizeof(text)) == 0 ? std::string(text) : std::string{};
    };
    CHECK(find("192.168.1.20") == "192.168.1.20");
    CHECK(find("localhost") == "127.0.0.1");
    CHECK(find("no-such-computer.invalid").empty() && find("").empty()); // RFC 6761: .invalid never exists.
    public_address::Finder own; // Again and again, as the network changes.
    for (int round = 0; round < 2; ++round) {
        own.start({}, {});
        bool arrived = false;
        for (int i = 0; i < 500 && !arrived; ++i) { arrived = own.arrived(); std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
        CHECK(arrived && own.local() == public_address::local() && own.internet().empty());
    }
    enet_deinitialize();
}

int main() {
    addresses();
    lookup();
    settings();
    chat_text();
    packing();
    commanding();
    std::puts("network play tests passed");
}
