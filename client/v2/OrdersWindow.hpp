#pragma once

#include "OrderPanels.hpp"
#include "protocol.hpp"
#include <QDialog>
#include <QElapsedTimer>

class QLineEdit;
class QListWidget;
class QTabWidget;

// Missions and rules of engagement of the player's own side, in one window: what
// the side is to do, who does it, and how it may fight while doing it (GR-044).
class OrdersWindow final : public QDialog {
    Q_OBJECT
public:
    explicit OrdersWindow(QWidget* parent = nullptr);
    // Called with every picture from the server.
    void update(const SnapshotPacket& picture, bool canCommand);
    void showMissions();
    void showRules(DoctrineScope scope, uint32_t id);
    void suggestPoint(const QPointF& world) { strategy_->suggest(world); }
    void setPoint(int which, double x, double y) { strategy_->setPoint(which, x, y); }
    void newMission(); // Also adds the unit below, if any.
    void newMissionFor(uint32_t unit) { joinNew_ = unit; newMission(); }
    void restart(); // Another scenario.

signals:
    void ordered(const StrategyPacket& order);
    void rulesOrdered(DoctrineScope scope, uint32_t id, uint32_t set, uint32_t reset, const Doctrine& values);
    void pickRequested(int which, const QString& name);
    void previewChanged(uint8_t mission, const Strategy& strategy, bool draft);

private:
    void refreshButtons();
    void refreshMissions(const SnapshotPacket& picture);
    void refreshUnits(const SnapshotPacket& picture);
    void choose(uint8_t mission);
    void compare(); // Is there something not ordered yet?
    QString name() const;

    QTabWidget* tabs_{nullptr};
    QListWidget* missions_{nullptr};
    QPushButton *new_{nullptr}, *end_{nullptr};
    QLabel* about_{nullptr};
    QLabel* nameLabel_{nullptr};
    QLineEdit* name_{nullptr};
    QPushButton* suggest_{nullptr};
    std::vector<std::string> countries_; // Of the side's units: how it names its missions (GR-111).
    Side side_{Side::Neutral};
    StrategyPanel* strategy_{nullptr};
    QLabel* unitsLabel_{nullptr};
    QListWidget* units_{nullptr};
    QPushButton* order_{nullptr};
    QPushButton* revert_{nullptr};
    QLabel* state_{nullptr};
    QListWidget* scope_{nullptr};
    RulesPanel* rules_{nullptr};
    std::vector<Mission> known_{};  // As last received; the side's own doctrine first, as number 0.
    Mission current_{};             // The one shown, as ordered.
    bool draft_{false}, canCommand_{false}, awaitNew_{false};
    uint32_t joinNew_{0};
    QElapsedTimer rulesEdited_{}, ordered_{}, assigned_{};
};
