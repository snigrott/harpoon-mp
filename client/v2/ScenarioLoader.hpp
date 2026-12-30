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
    // GR-104. Before setScenarios. playing: of the game that is going on, so that Restart keeps them.
    void setStyles(const nlohmann::json& styles, const nlohmann::json& playing) { styles_ = styles; playing_ = playing; }
    QString style(int side) const; // 0 BLUE, 1 RED. Empty: as the scenario says.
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
    QComboBox* style_[2]{};
    nlohmann::json styles_ = nlohmann::json::array(), playing_;
    QPushButton* play_{nullptr};
    QPushButton* fresh_{nullptr};
    QPushButton* edit_{nullptr};
    QLabel* status_{nullptr};
};
