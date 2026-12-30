#pragma once
#include "protocol.hpp"
#include <QObject>
#include <functional>
#include <vector>

class DisplayHistory;
class QAction;
class QDockWidget;
class QLabel;
class QMainWindow;
class QPushButton;
class QToolBar;
class QToolButton;
class QWidget;
class TacticalPlotWidget;
class TimeButtons;

// The windows of Harpoon Classic around the same map and the same orders: a command bar, the
// Strategic map with its arrows, the Group map, the Unit map and the Report window. It only
// shows the player's picture and calls functions of the main window; it sends nothing itself.
class ClassicView final : public QObject {
public:
    struct Command { const char* name; const char* tip; std::function<void()> act; std::function<bool(const TrackState*)> allowed; };

    ClassicView(QMainWindow* window, TacticalPlotWidget* group);
    void setCommands(std::function<void(int)> stepTime, std::function<void(int)> requestTime, const std::vector<Command>& commands,
                     std::function<void()> display, std::function<void()> full, std::function<void()> center);
    QWidget* central() const { return central_; } // The Group map under its title bar.
    TacticalPlotWidget* unitMap() const { return unit_; }
    const std::vector<QDockWidget*>& docks() const { return docks_; }
    void setShown(bool shown); // The bars; the docks belong to the layout of the main window.
    bool shown() const { return shown_; }
    void arrange();            // The docks in their usual places.
    void update(const SnapshotPacket& snapshot, const DisplayHistory& history, const TrackState* own, const TrackState* selected, bool canCommand);
    void follow(uint64_t id);  // What the Unit map is centered on.
    void refresh();            // Copies the choices for the map and marks the scale in use.

private:
    struct Zoom { QToolButton* button; int times; };
    QWidget* makeBar(const char* title, TacticalPlotWidget* map, int most, double wideNm, std::vector<Zoom>& boxes, QLabel** right);
    void markZoom(const std::vector<Zoom>& boxes, const TacticalPlotWidget* map, double wideNm);

    QMainWindow* window_;
    TacticalPlotWidget *group_, *unit_;
    QWidget *central_, *groupBar_, *strategic_, *pad_;
    QToolBar* bar_;
    QPushButton *slow_{}, *fast_{}, *display_{}, *full_{};
    TimeButtons* time_{};
    QLabel *clock_{}, *report_{};
    std::vector<Zoom> groupZoom_, unitZoom_;
    std::vector<QDockWidget*> docks_;
    std::vector<std::pair<QPushButton*, std::function<bool(const TrackState*)>>> buttons_;
    bool shown_{false};
    uint64_t followed_{0};
};
