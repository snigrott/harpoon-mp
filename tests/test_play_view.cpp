// Simple and Advanced Controls: who starts with which, and what the tutorials do.
#include "PlayView.hpp"
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

int main() {
    const QTemporaryDir folder;
    const auto file = [&](const char* name) { return folder.filePath(name); };

    // Somebody new gets Simple. It is stored, so later settings do not turn it into Advanced.
    QSettings fresh(file("new.ini"), QSettings::IniFormat);
    play_view::settle(fresh);
    CHECK(play_view::simple(fresh));
    fresh.setValue("start/side", "Blue");
    play_view::settle(fresh);
    CHECK(play_view::simple(fresh));

    // Somebody who has played keeps everything; the database editor alone is not playing.
    QSettings played(file("played.ini"), QSettings::IniFormat);
    played.setValue("start/side", "Blue");
    play_view::settle(played);
    CHECK(!play_view::simple(played));
    QSettings editor(file("editor.ini"), QSettings::IniFormat);
    editor.setValue("database/split", 1);
    play_view::settle(editor);
    CHECK(play_view::simple(editor));

    // Tutorials always start with Simple and leave the player's own choice alone.
    CHECK(play_view::starts_simple(played, "tutorial_1_ships.json"));
    CHECK(play_view::starts_simple(played, "scenarios/tutorial_3_helicopters.json"));
    CHECK(!play_view::starts_simple(played, "gulf.json") && !play_view::starts_simple(played, "my_tutorial_1.json"));
    CHECK(!play_view::simple(played));
    CHECK(play_view::starts_simple(fresh, "gulf.json"));

    // The player's choice stays.
    play_view::store(fresh, false);
    play_view::settle(fresh);
    CHECK(!play_view::simple(fresh));
    std::puts("play view: ok");
}
