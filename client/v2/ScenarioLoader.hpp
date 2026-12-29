#pragma once

#include "protocol.hpp"
#include <QDialog>
#include <nlohmann/json.hpp>

class QComboBox;
class QLabel;
class QPushButton;
class QTextBrowser;
class ScenarioList;

// Chooses the scenario to play or to edit.
class ScenarioLoader final : public QDialog {
    Q_OBJECT
public:
    explicit ScenarioLoader(Side side, QWidget* parent = nullptr);
    // scenarios: as scenario_files::list() gives them. Playing needs a server that
    // lets this player choose; `reason` says why not.
    void setScenarios(const nlohmann::json& scenarios, const QString& current, bool canPlay, const QString& reason);
    void setSide(Side side);
    void setStatus(const QString& text);
    void setCanEdit(bool can); // Not with Simple Controls.

signals:
    void playRequested(const QString& file, Side side);
    void editRequested(const QString& file); // Empty for a new one.

private:
    void showChoice();
    QString chosen() const;
    nlohmann::json scenarios_ = nlohmann::json::array();
    QString current_;
    bool canPlay_{false};
    ScenarioList* list_{nullptr};
    QTextBrowser* text_{nullptr};
    QComboBox* side_{nullptr};
    QPushButton* play_{nullptr};
    QPushButton* fresh_{nullptr};
    QPushButton* edit_{nullptr};
    QLabel* status_{nullptr};
};
