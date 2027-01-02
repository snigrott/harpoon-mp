#include "start_game.hpp"
#include "LocalServer.hpp"

#include <QDir>
#include <QCoreApplication>
#include <QDebug>
#include <QFileInfo>

LocalServer::LocalServer(QObject* parent) : QObject(parent) {
    process_.setProcessChannelMode(QProcess::MergedChannels);
    patience_.setSingleShot(true);
    connect(&patience_, &QTimer::timeout, this, [this] { fail("The server did not get ready in time. Try again, or restart the computer."); });
    connect(&process_, &QProcess::readyReadStandardOutput, this, &LocalServer::read);
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && !stopping_)
            fail("The server program could not be started: " + process_.errorString());
    });
    connect(&process_, &QProcess::finished, this, [this] {
        if (stopping_) return;
        read();
        if (ready_) emit ended();
        else fail(QString::fromStdString(start_game::failure(output_)));
    });
}

LocalServer::~LocalServer() { stop(); }

QString LocalServer::program() {
#ifdef Q_OS_WIN
    return QCoreApplication::applicationDirPath() + "/sim_server.exe";
#else
    return QCoreApplication::applicationDirPath() + "/sim_server";
#endif
}

void LocalServer::start(const QString& program, const QStringList& arguments, const char* ready) {
    stop();
    readyLine_ = ready ? ready : start_game::READY;
    output_.clear();
    ready_ = stopping_ = false;
    if (!QFileInfo(program).isFile()) {
        fail("The server program is missing: " + QDir::toNativeSeparators(program) + "\nInstall or build the game again.");
        return;
    }
    patience_.start(ReadyMs);
    process_.start(program, arguments);
}

void LocalServer::stop() {
    patience_.stop();
    stopping_ = true;
    if (!running()) return;
    process_.closeWriteChannel(); // Asks it to stop.
    if (process_.waitForFinished(30000)) return;
    qWarning("Local server did not stop within 30 seconds; forcing termination.");
    process_.kill(); // Last resort only.
    process_.waitForFinished(3000);
}

// Always emptied, or the server would wait for room in the pipe.
void LocalServer::read() {
    const QByteArray more = process_.readAllStandardOutput();
    if (ready_ || stopping_) return;
    output_ += more.toStdString();
    if (!start_game::is_ready(output_, readyLine_)) {
        if (more.isEmpty() || readyLine_ != start_game::RESUMED) return;
        patience_.start(ResumeMs); // Hours of play again: as long as it gets on.
        if (const auto to = start_game::resumed_to(output_); !to.empty()) emit progress(QString::fromStdString(to));
        return;
    }
    ready_ = true;
    output_.clear();
    patience_.stop();
    emit ready();
}

void LocalServer::fail(const QString& why) {
    if (stopping_) return;
    stop();
    emit failed(why);
}
