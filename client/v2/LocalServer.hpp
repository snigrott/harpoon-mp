#pragma once

#include <QObject>
#include <QProcess>
#include <QTimer>
#include <string>

// The server the start window runs on this computer. It ends with this object, and
// also when the client crashes, because it stops once its input closes
// (sim_server --stop-with-input).
class LocalServer final : public QObject {
    Q_OBJECT
public:
    explicit LocalServer(QObject* parent = nullptr);
    ~LocalServer() override;
    static QString program(); // Same installed server for every local mode.
    void start(const QString& program, const QStringList& arguments, const char* ready = nullptr); // ready: its line, start_game::READY otherwise.
    void stop(); // Says nothing afterwards.
    bool running() const { return process_.state() != QProcess::NotRunning; }

signals:
    void ready();                    // It can be joined.
    void progress(const QString& gameTime); // A saved game is being played again.
    void failed(const QString& why); // It never became ready.
    void ended();                    // It stopped by itself later on.

private:
    void read();
    void fail(const QString& why);
    const char* readyLine_ = nullptr;
    static constexpr int ResumeMs = 600000; // Without a word: half an hour of a big game on a slow computer.
    static constexpr int ReadyMs = 120000; // Reading the maps takes seconds, on a slow disk longer.
    QProcess process_;
    QTimer patience_;
    std::string output_;
    bool ready_{false}, stopping_{false};
};
