#pragma once

#include "OrderPanels.hpp"
#include "protocol.hpp"
#include <QDialog>
#include <QElapsedTimer>
#include <functional>

class QListWidget;
class QTabWidget;

// Doctrine and rules of engagement of the player's own side, in one window: what
// the side is to do, and how it may fight while doing it.
class OrdersWindow final : public QDialog {
    Q_OBJECT
public:
    explicit OrdersWindow(QWidget* parent = nullptr);
    // Called with every picture from the server.
    void update(const SnapshotPacket& picture, bool canCommand);
    void showDoctrine();
    void showRules(uint32_t unit); // Zero for the whole side.
    void suggestPoint(const QPointF& worldNm) { strategy_->suggest(worldNm); }
    void setPoint(int which, double x, double y) { strategy_->setPoint(which, x, y); }
    void restart(); // Another scenario.

signals:
    void strategyOrdered(const Strategy& strategy);
    void rulesOrdered(uint32_t unit, uint32_t set, uint32_t reset, const Doctrine& values); // Unit zero is the side.
    void pickRequested(int which, const QString& name);
    void previewChanged(const Strategy& strategy, bool draft);

private:
    void refreshButtons();
    QTabWidget* tabs_{nullptr};
    StrategyPanel* strategy_{nullptr};
    QPushButton* order_{nullptr};
    QPushButton* revert_{nullptr};
    QLabel* state_{nullptr};
    QListWidget* scope_{nullptr};
    RulesPanel* rules_{nullptr};
    Strategy current_{};
    bool draft_{false}, canCommand_{false};
    QElapsedTimer rulesEdited_{}, ordered_{};
};
