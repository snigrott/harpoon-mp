#include "server_settings.hpp" // Before Qt's macros.
#include "network_settings.hpp"
#include "settings_changes.hpp"
#include "start_game.hpp"
#include "LocalServer.hpp"
#include "game_strategy.hpp"
#include "enet_library.hpp"
#include "ClientSettings.hpp"
#include "ServerManager.hpp"
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLockFile>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTextCursor>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <signal.h>
#endif
#include <QVBoxLayout>

namespace {
using Json = server_config::Json;
QString pathText(const std::filesystem::path& p) { return QString::fromStdU16String(p.u16string()); }
QString pretty(const Json& j) { return QString::fromStdString(j.dump(2)); }
Json document(QPlainTextEdit* edit) { return Json::parse(edit->toPlainText().toStdString()); }
Json networkDocument(const std::filesystem::path& root) {
    auto j = server_config::parse(root / "config/network.json");
    const auto own = NetworkSettings::own_file(root);
    if (std::filesystem::exists(own)) j.merge_patch(server_config::parse(own));
    (void)NetworkSettings::read(j);
    return j;
}
// Only checks whether our detached child still exists; never signals a PID.
bool gone(qint64 pid) {
    if (pid <= 0) return false;
#ifdef Q_OS_WIN
    HANDLE handle = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (!handle) return GetLastError() == ERROR_INVALID_PARAMETER;
    const bool ended = WaitForSingleObject(handle,0) == WAIT_OBJECT_0;
    CloseHandle(handle);
    return ended;
#else
    return ::kill(static_cast<pid_t>(pid),0) < 0 && errno == ESRCH;
#endif
}

}
struct ServerManager::Settings { Json server, network; bool loaded = false; };

ServerManager::ServerManager(const std::filesystem::path& root, QWidget* parent)
    : QDialog(parent), settings_(std::make_unique<Settings>()), root_(root) {
    setWindowTitle("Server Manager"); setObjectName("ServerManager"); resize(850, 740);
    auto* layout = new QVBoxLayout(this);
    auto* note = new QLabel("Local dedicated server. Closing this window does not stop it. Settings are read at startup; save and restart to apply changes.");
    note->setWordWrap(true); layout->addWidget(note);
    state_ = new QLabel("Not running"); players_ = new QLabel; players_->setWordWrap(true);
    players_->setTextFormat(Qt::PlainText); state_->setTextFormat(Qt::PlainText);
    layout->addWidget(state_); layout->addWidget(players_);
    auto* controls = new QHBoxLayout;
    start_ = new QPushButton("Start"); stop_ = new QPushButton("Stop"); restart_ = new QPushButton("Restart");
    for (auto* b : {start_, stop_, restart_}) controls->addWidget(b);
    controls->addStretch(); layout->addLayout(controls);
    auto* tabs = new QTabWidget;
    server_ = new QPlainTextEdit; network_ = new QPlainTextEdit; logs_ = new QPlainTextEdit;
    for (auto* edit : {server_,network_,logs_}) edit->setLineWrapMode(QPlainTextEdit::NoWrap);
    logs_->setReadOnly(true);
    tabs->addTab(server_, "Server settings (JSON)");
    tabs->addTab(network_, "Network settings (JSON)");
    tabs->addTab(logs_, "Server log");
    layout->addWidget(tabs, 1);
    auto* edits = new QHBoxLayout;
    auto* reloadButton = new QPushButton("Reload"); auto* checkButton = new QPushButton("Check"); auto* saveButton = new QPushButton("Save");
    for (auto* b : {reloadButton,checkButton,saveButton}) edits->addWidget(b);
    edits->addStretch(); layout->addLayout(edits);
    message_ = new QLabel; message_->setWordWrap(true); message_->setTextFormat(Qt::PlainText); layout->addWidget(message_);
    const auto folder = pathText(player_folder::of(root_));
    QDir().mkpath(folder);
    lock_ = std::make_unique<QLockFile>(folder + "/server-manager.lock");
    lock_->setStaleLockTime(0);
    if (!lock_->tryLock()) {
        message_->setText("Another Server Manager is open, or the player folder is not writable.");
        for (auto* b : {start_,stop_,restart_,reloadButton,checkButton,saveButton}) b->setEnabled(false);
        return;
    }
    control_ = ClientSettings().value("server-manager/control").toString();
    pid_ = ClientSettings().value("server-manager/pid").toLongLong();
    connect(reloadButton,&QPushButton::clicked,this,[this] {
        if (!settings_->loaded || QMessageBox::question(this,"Reload settings","Discard unsaved edits and reload both files?") == QMessageBox::Yes) reload();
    });
    connect(checkButton,&QPushButton::clicked,this,[this] { check(false); });
    connect(saveButton,&QPushButton::clicked,this,[this] { check(true); });
    connect(start_,&QPushButton::clicked,this,[this] { launch(); });
    connect(stop_,&QPushButton::clicked,this,[this] { requestStop(false); });
    connect(restart_,&QPushButton::clicked,this,[this] { requestStop(true); });
    reload();
    auto* timer = new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this] { refresh(); });
    timer->start(1000); refresh();
}
ServerManager::~ServerManager() = default;

void ServerManager::reload() {
    try {
        settings_->server = server_config::load(root_).effective;
        settings_->network = networkDocument(root_);
        server_->setPlainText(pretty(settings_->server));
        network_->setPlainText(pretty(settings_->network));
        settings_->loaded = true;
        message_->setText("Loaded effective settings. Only changed values are saved to player files.");
    } catch (const std::exception& e) {
        settings_->loaded = false;
        message_->setText(QString::fromUtf8(e.what()) + "\nFix the file on disk, then Reload. Nothing was overwritten.");
    }
}
bool ServerManager::check(bool save) {
    try {
        if (!settings_->loaded) throw std::runtime_error("Reload valid settings before editing.");
        auto s = document(server_), n = document(network_);
        const auto typed = server_config::read(root_,s);
        const auto net = NetworkSettings::read(n);
        ENetAddress address{};
        const auto bind = start_game::listen_address(net,net.open_to_others);
        if (enet_address_set_host_ip(&address,bind.c_str()) != 0)
            throw std::runtime_error("The address to listen on must be an IPv4 address: " + bind);
        if (!n.is_object() || n.size() != settings_->network.size()) throw std::runtime_error("Keep all network settings and do not add unknown keys.");
        for (const auto& [key,value] : n.items()) if (!settings_->network.contains(key)) throw std::runtime_error("Unknown network setting: " + key);
        const auto catalog = game_strategy::Catalog::load(root_);
        if (typed.resume.empty()) for (const auto& style : {typed.style_blue,typed.style_red})
            if (!catalog.style(style)) throw std::runtime_error("Unknown play style: " + style);
        for (const auto& file : {typed.scenario,typed.resume})
            if (!file.empty() && !std::filesystem::is_regular_file(file)) throw std::runtime_error("Cannot find " + file.string());
        if (save) {
            if (server_config::load(root_).effective != settings_->server || networkDocument(root_) != settings_->network)
                throw std::runtime_error("Settings changed on disk. Reload before saving.");
            const auto sc = settings_changes(settings_->server,s), nc = settings_changes(settings_->network,n);
            if (!sc.empty()) {
                settings_->server = server_config::save(root_,sc).effective;
                server_->setPlainText(pretty(settings_->server));
            }
            if (!nc.empty()) {
                if (!NetworkSettings::save(root_,nc)) throw std::runtime_error("Network settings could not be saved; any server settings saved earlier were retained.");
                settings_->network = networkDocument(root_);
                network_->setPlainText(pretty(settings_->network));
            }
        }
        message_->setText(save ? "Settings saved. Restart the dedicated server to apply changes." : "Settings are valid.");
        return true;
    } catch (const std::exception& e) { message_->setText(QString::fromUtf8(e.what())); return false; }
}
void ServerManager::launch() {
    if (active_ || !check(true)) return;
    QTemporaryDir folder(pathText(player_folder::of(root_)) + "/server-control-XXXXXX");
    if (!folder.isValid()) { message_->setText("Cannot create a private server control directory."); return; }
    QProcess process;
    process.setProgram(LocalServer::program());
    QStringList args;
    for (const auto& arg : start_game::dedicated_arguments(root_,scenario_files::from_utf8(folder.path().toStdString())))
        args << QString::fromStdString(arg);
    process.setArguments(args);
    process.setWorkingDirectory(pathText(root_));
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(folder.path()+"/launch.log");
    process.setStandardErrorFile(folder.path()+"/errors.log");
    if (!process.startDetached(&pid_)) { message_->setText("Could not start server: " + process.errorString()); return; }
    folder.setAutoRemove(false);
    control_ = folder.path(); log_.clear(); lastLog_.clear();
    ClientSettings settings; settings.setValue("server-manager/control",control_); settings.setValue("server-manager/pid",pid_); settings.sync();
    active_ = true; refresh();
}
void ServerManager::requestStop(bool restart) {
    if (!active_) return;
    if (restart && !check(true)) return;
    QFile stop(control_+"/stop");
    if (!stop.open(QIODevice::WriteOnly)) { message_->setText("Cannot request a local server stop."); return; }
    stop.close(); restarting_ = restart;
    message_->setText("Stopping gracefully; waiting for the journal to close.");
}
void ServerManager::refresh() {
    QString text = "Not running", names;
    active_ = false;
    if (!control_.isEmpty()) {
        QFile status(control_+"/status.json");
        Json j = Json::object();
        if (status.open(QIODevice::ReadOnly)) j = Json::parse(status.readAll().toStdString(),nullptr,false);
        const auto state = j.is_object() ? j.value("state",std::string("starting")) : std::string("starting");
        active_ = state != "stopped" && state != "failed";
        if (state == "running") {
            text = QString("Running | UDP %1 | Game time %2 s").arg(j.value("port",0)).arg(j.value("game_seconds",0.0),0,'f',1);
            for (const auto& player : j.value("players",Json::array()))
                names += QString::fromStdString(player.value("name",std::string{})+" ("+player.value("side",std::string{})+")  ");
            if (names.isEmpty()) names = "No joined players";
            log_ = QString::fromStdString(j.value("log",std::string{}));
        } else if (state == "starting") text = "Starting server…";
        else text = QString::fromStdString(state + ": " + j.value("reason",std::string{}));
        const QFileInfo info(status);
        if (active_ && info.exists() && info.lastModified().secsTo(QDateTime::currentDateTime()) > 30)
            text += " — status stale; check logs (server may be busy or stopped unexpectedly)";
        if (active_ && gone(pid_)) { active_ = false; text = "Server exited without a final status; see the log."; restarting_ = false; }
        if (active_ && QFileInfo::exists(control_+"/stop")) text += " — stop requested";
        QString output;
        const auto tail = [](const QString& file) {
            QFile f(file); if (!f.open(QIODevice::ReadOnly)) return QString{};
            f.seek(qMax<qint64>(0,f.size()-64000)); return QString::fromUtf8(f.readAll());
        };
        output = tail(log_.isEmpty() ? control_+"/launch.log" : log_);
        const auto errors = tail(control_+"/errors.log");
        if (!errors.isEmpty()) output += "\n" + errors;
        if (output != lastLog_) {
            logs_->setPlainText(output); logs_->moveCursor(QTextCursor::End); lastLog_ = output;
        }
        if (!active_ && restarting_) { restarting_ = false; if (state == "stopped") { launch(); return; } }
    }
    state_->setText(text); players_->setText(names);
    start_->setEnabled(!active_ && settings_->loaded);
    stop_->setEnabled(active_ && !QFileInfo::exists(control_+"/stop"));
    restart_->setEnabled(active_ && !QFileInfo::exists(control_+"/stop"));
}
