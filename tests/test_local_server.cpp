// The server process of the start window. This program plays the server itself.
#include "start_game.hpp"
#include "LocalServer.hpp"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
int serve(const char* how, const char* mark) {
    if (std::strcmp(how, "busy") == 0) {
        std::fprintf(stderr, "%s. The port may already be in use or unavailable.\n", start_game::PORT_IN_USE);
        return 1;
    }
    std::printf("loading\n%sconvoy.json\n", start_game::READY);
    std::fflush(stdout);
    if (std::strcmp(how, "crash") == 0) return 3;
    for (int i = 0; i < 20000; ++i) std::printf("more than fits into a pipe\n"); // Must not block.
    std::fflush(stdout);
    while (std::fgetc(stdin) != EOF) {}
    if (std::FILE* file = std::fopen(mark, "w")) std::fclose(file); // Ended by itself, not killed.
    return 0;
}
}

int main(int argc, char** argv) {
    if (argc == 4 && std::strcmp(argv[1], "serve") == 0) return serve(argv[2], argv[3]);
    QCoreApplication app(argc, argv);
    const QString self = QCoreApplication::applicationFilePath();
    QTemporaryDir folder;
    const QString mark = folder.filePath("ended");
    int ready = 0, ended = 0;
    QString why;
    const auto wait = [&](const auto& done) {
        QElapsedTimer time;
        time.start();
        while (!done() && time.elapsed() < 20000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        CHECK(done());
    };
    {
        LocalServer server;
        QObject::connect(&server, &LocalServer::ready, [&] { ++ready; });
        QObject::connect(&server, &LocalServer::ended, [&] { ++ended; });
        QObject::connect(&server, &LocalServer::failed, [&](const QString& text) { why = text; });

        server.start(folder.filePath("sim_server"), {});
        CHECK(why.contains("missing") && !server.running());
        why.clear();
        server.start(self, {"serve", "busy", mark});
        wait([&] { return !why.isEmpty(); });
        CHECK(why.contains("already running") && ready == 0);
        why.clear();
        server.start(self, {"serve", "crash", mark}); // Stops after the game has begun.
        wait([&] { return ended == 1; });
        CHECK(ready == 1 && why.isEmpty());

        server.start(self, {"serve", "well", mark});
        wait([&] { return ready == 2; });
        CHECK(server.running() && !QFile::exists(mark));
        QElapsedTimer busy;
        busy.start();
        while (busy.elapsed() < 500) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    } // Leaving ends the server.
    CHECK(QFile::exists(mark) && ended == 1 && why.isEmpty());
    std::puts("local server tests passed");
}
