#include "ClassicView.hpp"
#include "TacticalPlotWidget.hpp"
#include "TimeButtons.hpp"
#include "contact_presentation.hpp"
#include "game_doctrine.hpp"

#include <QDockWidget>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

namespace {
// How much sea the maps show across at 1x.
constexpr double GroupWideNm = 2560.0, UnitWideNm = 160.0;

class StrategicMap final : public QWidget {
public:
    StrategicMap(TacticalPlotWidget* map, QWidget* parent) : QWidget(parent), map_(map) {
        setMinimumSize(150, 110);
        setToolTip("The whole theater. The green box is what the Group map shows; click to move it.");
    }
    QSize sizeHint() const override { return {210, 150}; }
protected:
    void paintEvent(QPaintEvent*) override { QPainter p(this); map_->paintStrategic(p, size()); }
    void mousePressEvent(QMouseEvent* e) override { map_->clickStrategic(e->position(), size()); update(); }
private:
    TacticalPlotWidget* map_;
};
}

ClassicView::ClassicView(QMainWindow* window, TacticalPlotWidget* group) : QObject(window), window_(window), group_(group) {
    central_ = new QWidget(window);
    auto* column = new QVBoxLayout(central_);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    groupBar_ = makeBar("GROUP", group_, 128, GroupWideNm, groupZoom_, &clock_);
    column->addWidget(groupBar_);
    column->addWidget(group_, 1);

    bar_ = new QToolBar("Command and Control", window);
    bar_->setObjectName("ClassicCommandBar");
    bar_->setMovable(false);
    bar_->toggleViewAction()->setVisible(false);
    window->addToolBar(Qt::TopToolBarArea, bar_);

    const auto dock = [&](const char* title, const char* name, QWidget* content) {
        auto* made = new QDockWidget(title, window);
        made->setObjectName(name);
        made->setWidget(content);
        docks_.push_back(made);
        return made;
    };
    auto* left = new QWidget(window);
    auto* leftColumn = new QVBoxLayout(left);
    leftColumn->setContentsMargins(3, 3, 3, 3);
    strategic_ = new StrategicMap(group_, left);
    leftColumn->addWidget(strategic_, 1);
    pad_ = new QWidget(left);
    pad_->setObjectName("NavPad");
    leftColumn->addWidget(pad_, 0, Qt::AlignHCenter);
    dock("Strategic", "ClassicStrategicDock", left);

    auto* unitWindow = new QWidget(window);
    auto* unitColumn = new QVBoxLayout(unitWindow);
    unitColumn->setContentsMargins(0, 0, 0, 0);
    unitColumn->setSpacing(0);
    unit_ = new TacticalPlotWidget(unitWindow);
    unit_->setOverviewVisible(false);
    unit_->setMinimumSize(240, 160);
    unit_->setFocusProxy(group_); // The keys go on working after a click here.
    unitColumn->addWidget(makeBar("UNIT", unit_, 8, UnitWideNm, unitZoom_, nullptr));
    unitColumn->addWidget(unit_, 1);
    dock("Unit Window", "ClassicUnitDock", unitWindow);

    auto* reportWindow = new QWidget(window);
    auto* reportColumn = new QVBoxLayout(reportWindow);
    report_ = new QLabel(reportWindow);
    report_->setObjectName("ClassicReport");
    report_->setTextFormat(Qt::PlainText); // Names may come from a scenario file.
    report_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    report_->setWordWrap(true);
    reportColumn->addWidget(report_, 1);
    auto* row = new QHBoxLayout;
    display_ = new QPushButton("Display…", reportWindow);
    display_->setToolTip("Contact Report: everything known about the selected unit or contact");
    full_ = new QPushButton("Full…", reportWindow);
    full_->setToolTip("Unit Status: weapons, sensors and orders of the unit under command");
    row->addWidget(display_);
    row->addWidget(full_);
    reportColumn->addLayout(row);
    dock("Report", "ClassicReportDock", reportWindow);
    for (QDockWidget* made : docks_) made->hide();

    // The maps have no signal for every change of view; a few looks a second are enough.
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] { if (shown_) refresh(); });
    timer->start(200);
    setShown(false);
}

QWidget* ClassicView::makeBar(const char* title, TacticalPlotWidget* map, int most, double wideNm, std::vector<Zoom>& boxes, QLabel** right) {
    auto* bar = new QWidget;
    bar->setObjectName("ClassicBar");
    bar->setAttribute(Qt::WA_StyledBackground);
    auto* row = new QHBoxLayout(bar);
    row->setContentsMargins(4, 2, 6, 2);
    row->setSpacing(1);
    for (int times = 1; times <= most; times *= 2) {
        auto* box = new QToolButton(bar);
        box->setObjectName("ZoomBox");
        box->setText(QString("%1x").arg(times));
        box->setCheckable(true);
        box->setFocusPolicy(Qt::NoFocus);
        box->setFixedSize(times > 9 ? 34 : 24, 19);
        connect(box, &QToolButton::clicked, this, [this, map, times, wideNm] {
            map->setPixelsPerNm(map->width() * times / wideNm);
            refresh();
        });
        row->addWidget(box);
        boxes.push_back({box, times});
    }
    row->addSpacing(8);
    row->addWidget(new QLabel(title, bar));
    row->addStretch(1);
    auto* text = new QLabel(bar);
    row->addWidget(text);
    if (right) *right = text;
    return bar;
}

void ClassicView::setCommands(std::function<void(int)> stepTime, std::function<void(int)> requestTime, const std::vector<Command>& commands,
                              std::function<void()> display, std::function<void()> full, std::function<void()> center) {
    const auto button = [this](const QString& text, const QString& tip) {
        auto* made = new QPushButton(text, bar_);
        made->setObjectName("CommandButton");
        made->setToolTip(tip);
        made->setFocusPolicy(Qt::NoFocus);
        bar_->addWidget(made);
        return made;
    };
    slow_ = button("Slow", "Let time run slower ([)");
    connect(slow_, &QPushButton::clicked, this, [stepTime] { stepTime(-1); });
    time_ = new TimeButtons(std::move(requestTime), bar_);
    bar_->addWidget(time_);
    fast_ = button("+ Fast", "Let time run faster (])");
    connect(fast_, &QPushButton::clicked, this, [stepTime] { stepTime(1); });
    bar_->addSeparator();
    for (const Command& command : commands) {
        auto* made = button(command.name, command.tip);
        connect(made, &QPushButton::clicked, this, [act = command.act] { act(); });
        buttons_.push_back({made, command.allowed});
    }
    connect(display_, &QPushButton::clicked, this, [display] { display(); });
    connect(full_, &QPushButton::clicked, this, [full] { full(); });

    auto* grid = new QGridLayout(pad_);
    grid->setContentsMargins(4, 4, 4, 4);
    grid->setSpacing(3);
    const char* arrows[] = {"↖", "↑", "↗", "←", "●", "→", "↙", "↓", "↘"};
    for (int i = 0; i < 9; ++i) {
        auto* arrow = new QPushButton(QString::fromUtf8(arrows[i]), pad_);
        arrow->setObjectName("NavButton");
        arrow->setFixedSize(30, 26);
        arrow->setAutoRepeat(i != 4);
        arrow->setFocusPolicy(Qt::NoFocus);
        const double east = i % 3 - 1, north = 1 - i / 3;
        arrow->setToolTip(i == 4 ? "Center on the selected unit" : "Move the Group map");
        connect(arrow, &QPushButton::clicked, this, [this, i, east, north, center] {
            if (i == 4) center(); else group_->panBy(east * 0.15, north * 0.15);
            strategic_->update();
        });
        grid->addWidget(arrow, i / 3, i % 3);
    }
}

void ClassicView::setShown(bool shown) {
    shown_ = shown;
    groupBar_->setVisible(shown);
    bar_->setVisible(shown);
    for (QDockWidget* dock : docks_) {
        dock->toggleViewAction()->setVisible(shown);
        if (!shown) dock->hide();
    }
}

void ClassicView::arrange() {
    for (QDockWidget* dock : docks_) dock->setFloating(false);
    window_->addDockWidget(Qt::LeftDockWidgetArea, docks_[0]);
    window_->addDockWidget(Qt::BottomDockWidgetArea, docks_[1]);
    window_->splitDockWidget(docks_[1], docks_[2], Qt::Horizontal);
    for (QDockWidget* dock : docks_) dock->show();
    window_->resizeDocks({docks_[0]}, {240}, Qt::Horizontal);
    window_->resizeDocks({docks_[1]}, {window_->height() * 2 / 5}, Qt::Vertical);
    window_->resizeDocks({docks_[1], docks_[2]}, {window_->width() * 3 / 5, window_->width() * 2 / 5}, Qt::Horizontal);
}

void ClassicView::follow(uint64_t id) {
    if (followed_ == id && unit_->followedId() == id) return;
    followed_ = id;
    unit_->setFollowedId(id);
}

void ClassicView::markZoom(const std::vector<Zoom>& boxes, const TacticalPlotWidget* map, double wideNm) {
    const double times = map->pixelsPerNm() * wideNm / std::max(1, map->width());
    for (const Zoom& box : boxes) box.button->setChecked(std::abs(times / box.times - 1.0) < 0.04);
}

void ClassicView::refresh() {
    unit_->copyDisplay(*group_);
    markZoom(groupZoom_, group_, GroupWideNm);
    markZoom(unitZoom_, unit_, UnitWideNm);
    strategic_->update();
}

void ClassicView::update(const SnapshotPacket& snapshot, const DisplayHistory& history, const TrackState* own, const TrackState* selected, bool canCommand) {
    if (!shown_) return;
    unit_->setWorldState(snapshot, history);
    time_->update(snapshot.time_rate, snapshot.time_rate_wanted);
    const auto seconds = static_cast<long long>(snapshot.sim_time_sec);
    clock_->setText(QString("Elapsed %1:%2:%3:%4").arg(seconds / 86400).arg(seconds / 3600 % 24, 2, 10, QChar('0'))
        .arg(seconds / 60 % 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0')));
    for (const auto& [button, allowed] : buttons_) button->setEnabled(canCommand && allowed(own));

    const TrackState* shown = selected ? selected : own;
    QStringList lines;
    if (!shown) lines << "Click a unit or contact on a map.";
    else {
        lines << QString::fromStdString(map_contact_name(*shown));
        if (shown->motion_known || shown->solution == ContactSolution::Exact)
            lines << QString("Speed: %1 kts   Course: %2 degrees").arg(shown->speed_kts, 0, 'f', 0).arg(shown->heading_deg, 0, 'f', 0);
        else lines << "Speed: unknown   Course: unknown";
        if (const std::string level = map_level_text(*shown); !level.empty()) lines << QString::fromStdString(level);
        if (shown->solution == ContactSolution::Exact && !shown->is_missile) {
            int ready = 0;
            for (uint8_t i = 0; i < shown->weapon_count; ++i) ready += shown->weapons[i].ready && shown->weapons[i].ammo ? 1 : 0;
            lines << QString("Weapons ready: %1   Radar: %2").arg(ready).arg(shown->radar_active ? "Active" : "Passive");
            lines << "WRA: " + QString::fromStdString(game_doctrine::wra_text(shown->doctrine));
            // The arms that are left, as many as there is room for.
            int listed = 0;
            for (uint8_t i = 0; i < shown->weapon_count && listed < 8; ++i) {
                const WeaponState& weapon = shown->weapons[i];
                if (!weapon.max_ammo || weapon.range_nm <= 0.0f) continue;
                lines << QString("   %1   %2 of %3").arg(QString::fromUtf8(weapon.name)).arg(weapon.ammo).arg(weapon.max_ammo);
                ++listed;
            }
            if (shown->route_count) lines << QString("Course legs: %1").arg(shown->route_count);
            if (shown->follow_count) lines << (shown->station == Station::AnySide ? QString("Following %1 at %2 nm").arg(shown->follow_count).arg(shown->follow_nm)
                : QString("Station: %1 nm, %2 degrees %3").arg(shown->follow_nm).arg(shown->station_deg, 3, 'f', 0, QChar('0')).arg(shown->station == Station::Relative ? "from the bow" : "true"));
        } else if (shown->solution == ContactSolution::BearingOnly) lines << QString("Bearing only: %1 degrees").arg(shown->bearing_deg, 0, 'f', 0);
        else if (shown->uncertainty_major_nm > 0.05f) lines << QString("Position within %1 nm").arg(shown->uncertainty_major_nm, 0, 'f', 1);
    }
    report_->setText(lines.join('\n'));
    display_->setEnabled(selected != nullptr);
    full_->setEnabled(own != nullptr);
    follow(shown && shown->solution != ContactSolution::BearingOnly ? shown->id : own ? own->id : 0);
    refresh();
}
