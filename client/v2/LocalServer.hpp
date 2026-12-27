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
    void start(const QString& program, const QStringList& arguments);
    void stop(); // Says nothing afterwards.
    bool running() const { return process_.state() != QProcess::NotRunning; }

signals:
    void ready();                    // It can be joined.
    void failed(const QString& why); // It never became ready.
    void ended();                    // It stopped by itself later on.

private:
    void read();
    void fail(const QString& why);
    static constexpr int ReadyMs = 120000; // Reading the maps takes seconds, on a slow disk longer.
    QProcess process_;
    QTimer patience_;
    std::string output_;
    bool ready_{false}, stopping_{false};
};
