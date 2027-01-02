#pragma once
#include <filesystem>
#include <QDialog>
#include <QString>
#include <memory>

class QLabel;
class QPushButton;
class QPlainTextEdit;
class QLockFile;

// Local administrator only: no game connection and no remote admin protocol.
class ServerManager final : public QDialog {
public:
    explicit ServerManager(const std::filesystem::path& root, QWidget* parent = nullptr);
    ~ServerManager() override;
private:
    struct Settings;
    std::unique_ptr<Settings> settings_;
    std::unique_ptr<QLockFile> lock_;
    std::filesystem::path root_;
    QString control_, log_, lastLog_;
    QLabel *message_, *state_, *players_;
    QPlainTextEdit *server_, *network_, *logs_;
    QPushButton *start_, *stop_, *restart_;
    qint64 pid_ = 0;
    bool restarting_ = false, active_ = false;
    void reload();
    bool check(bool save);
    void launch();
    void requestStop(bool restart);
    void refresh();
};
