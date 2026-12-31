#pragma once
// GR-050: every aircraft of the player's side, on deck and in the air, and the orders
// for it. Stays open beside the map; the server does all the work.
#include "game_air_operations.hpp"
#include "protocol.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <vector>

class AirOperationsWindow : public QDialog {
public:
    std::function<void(uint32_t aircraft, AirOrder order, bool acceptRisk, uint32_t base)> order;
    std::function<void(uint32_t aircraft, const PatrolState& patrol)> patrol; // GR-092. Without a guide: ends it.
    std::function<void(uint64_t)> chosen; // An aircraft in the air was double-clicked.

    explicit AirOperationsWindow(QWidget* parent) : QDialog(parent) {
        setWindowTitle("Air Operations");
        resize(860, 460);
        auto* layout = new QVBoxLayout(this);
        auto* top = new QHBoxLayout;
        top->addWidget(new QLabel("Ship or base", this));
        host_ = new QComboBox(this);
        host_->setObjectName("AirHost");
        top->addWidget(host_, 1);
        layout->addLayout(top);
        about_ = new QLabel(this);
        about_->setWordWrap(true);
        layout->addWidget(about_);
        table_ = new QTableWidget(0, 5, this);
        table_->setObjectName("AirTable");
        table_->setHorizontalHeaderLabels({"Aircraft", "Type", "At", "Status", "Time / fuel"});
        table_->verticalHeader()->setVisible(false);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setSelectionBehavior(QAbstractItemView::SelectRows);
        table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table_->horizontalHeader()->setStretchLastSection(true);
        layout->addWidget(table_, 1);
        risk_ = new QCheckBox("Launch even when the sea is too high", this);
        risk_->setToolTip("Each sea state above the safe one adds 20% to the chance that the aircraft is lost on leaving.");
        layout->addWidget(risk_);
        auto* buttons = new QHBoxLayout;
        const auto button = [&](const char* text, const char* help, AirOrder what) {
            auto* b = new QPushButton(text, this);
            b->setToolTip(help);
            b->setAutoDefault(false);
            connect(b, &QPushButton::clicked, this, [this, what] { send(what); });
            buttons->addWidget(b);
            return b;
        };
        prepare_ = button("Get Ready", "Arms and alerts the aircraft, and then holds it at Ready 5 for an hour.", AirOrder::Prepare);
        launch_ = button("Launch", "Leaves as soon as it is ready and the deck or runway is free. Select several with Shift or Ctrl (Cmd on a Mac) to launch them together. They then circle near by.", AirOrder::Launch);
        stand_ = button("Stand Down", "Ends the preparations. Weapons already loaded stay on.", AirOrder::StandDown);
        return_ = button("Return and Land", "For aircraft in the air: to their own ship or base, or to the nearest that can take them.", AirOrder::Return);
        patrol_ = new QPushButton("Patrol…", this);
        patrol_->setToolTip("The selected aircraft take turns at a place around a ship or base. The next one leaves in time to relieve the one that is there.");
        endPatrol_ = new QPushButton("End Patrol", this);
        endPatrol_->setToolTip("The selected aircraft take no more turns. Those in the air come home.");
        for (auto* b : {patrol_, endPatrol_}) { b->setAutoDefault(false); buttons->addWidget(b); }
        connect(patrol_, &QPushButton::clicked, this, [this] { askPatrol(); });
        connect(endPatrol_, &QPushButton::clicked, this, [this] {
            if (patrol) for (const auto* item : table_->selectedItems()) if (item->column() == 0 && item->data(OnPatrol).toBool()) patrol(item->data(Qt::UserRole).toUInt(), {});
        });
        buttons->addStretch(1);
        layout->addLayout(buttons);
        connect(host_, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
        connect(table_, &QTableWidget::itemSelectionChanged, this, [this] { enable(); });
        connect(table_, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
            if (const auto* item = table_->item(row, 0); item && item->data(Flying).toBool() && chosen) chosen(item->data(Qt::UserRole).toULongLong());
        });
    }

    void show(uint32_t host) {
        pick_ = host;
        QDialog::show();
        raise();
        refresh();
    }

    void update(const SnapshotPacket& picture, bool canOrder) {
        picture_ = picture;
        canOrder_ = canOrder;
        if (isVisible()) refresh();
    }

private:
    static constexpr int Flying = Qt::UserRole + 1;
    static constexpr int Prepared = Qt::UserRole + 2;
    static constexpr int OnPatrol = Qt::UserRole + 3;

    const TrackState* unit(uint64_t id) const {
        for (size_t i = 0; i < picture_.track_count; ++i)
            if (picture_.tracks[i].id == id && picture_.tracks[i].solution == ContactSolution::Exact) return &picture_.tracks[i];
        return nullptr;
    }
    QString patrol_text(const PatrolState& p) const {
        if (!p.guide) return {};
        const auto* guide = unit(p.guide);
        return QString("; patrol %1 nm %2° %3 %4").arg(p.nm, 0, 'g', 3).arg(p.deg, 3, 'f', 0, QChar('0'))
            .arg(p.station == Station::True ? "true from" : "off", guide ? QString::fromUtf8(guide->label) : QString("a ship"));
    }

    // GR-092.
    void askPatrol() {
        std::vector<uint32_t> planes;
        PatrolState now;
        uint32_t home = 0;
        for (const auto* item : table_->selectedItems()) {
            if (item->column() != 0) continue;
            planes.push_back(item->data(Qt::UserRole).toUInt());
            for (const auto& a : picture_.aircraft) if (a.id == planes.back()) { home = a.host_id; if (a.patrol.guide) now = a.patrol; }
            if (const auto* t = unit(planes.back())) { if (!home) home = t->home_id; if (t->patrol.guide) now = t->patrol; }
        }
        if (planes.empty() || !patrol) return;
        QDialog dialog(this);
        dialog.setWindowTitle("Air Patrol");
        auto* form = new QFormLayout(&dialog);
        auto* guide = new QComboBox(&dialog);
        for (size_t i = 0; i < picture_.track_count; ++i) {
            const auto& t = picture_.tracks[i];
            if (t.solution == ContactSolution::Exact && !t.is_missile && !t.is_aircraft && !t.abandoned) guide->addItem(QString::fromUtf8(t.label), static_cast<uint>(t.id));
        }
        guide->setCurrentIndex(std::max(0, guide->findData(static_cast<uint>(now.guide ? now.guide : home))));
        auto* nm = new QDoubleSpinBox(&dialog);
        nm->setRange(0.5, 50.0); nm->setDecimals(1); nm->setSuffix(" nm"); nm->setValue(now.guide ? now.nm : 20.0);
        auto* deg = new QSpinBox(&dialog);
        deg->setRange(0, 359); deg->setWrapping(true); deg->setSingleStep(15); deg->setSuffix("°"); deg->setValue(now.guide ? static_cast<int>(now.deg) : 0);
        auto* turns = new QCheckBox("Counted from the bow: turns with the ship", &dialog);
        turns->setToolTip("Off: counted from north, for a threat from one direction");
        turns->setChecked(!now.guide || now.station == Station::Relative);
        auto* count = new QSpinBox(&dialog);
        count->setRange(1, MAX_PATROL_COUNT); count->setValue(now.guide ? now.count : 1);
        form->addRow("Around", guide);
        form->addRow("Distance", nm);
        form->addRow("Bearing", deg);
        form->addRow(QString(), turns);
        form->addRow("Kept up at a time", count);
        auto* note = new QLabel(&dialog);
        note->setWordWrap(true);
        const auto tell = [note, count, n = static_cast<int>(planes.size())] {
            note->setText(n <= count->value() ? QString("%1 aircraft selected: there will be gaps while they refuel. Select more to take turns.").arg(n)
                : QString("%1 aircraft take turns.").arg(n));
        };
        connect(count, &QSpinBox::valueChanged, &dialog, tell);
        tell();
        form->addRow(note);
        auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        box->button(QDialogButtonBox::Ok)->setText("Begin Patrol");
        connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        form->addRow(box);
        if (dialog.exec() != QDialog::Accepted || guide->currentIndex() < 0) return;
        const PatrolState wanted{guide->currentData().toUInt(), static_cast<float>(nm->value()), static_cast<float>(deg->value()),
            turns->isChecked() ? Station::Relative : Station::True, static_cast<uint8_t>(count->value())};
        for (const uint32_t id : planes) patrol(id, wanted);
    }

    static QString time_text(double minutes) {
        const int whole = static_cast<int>(std::ceil(minutes));
        return whole >= 60 ? QString("%1 h %2 min").arg(whole / 60).arg(whole % 60) : QString("%1 min").arg(whole);
    }

    void refresh() {
        namespace air = game_air_operations;
        std::map<uint32_t, const TrackState*> hosts;
        for (size_t i = 0; i < picture_.track_count; ++i) {
            const auto& t = picture_.tracks[i];
            if (t.solution == ContactSolution::Exact && t.air_capacity) hosts[static_cast<uint32_t>(t.id)] = &t;
        }
        {
            const QSignalBlocker block(host_);
            QVariant keep = pick_ ? QVariant(*pick_) : host_->currentData();
            std::vector<uint32_t> listed;
            for (int i = 1; i < host_->count(); ++i) listed.push_back(host_->itemData(i).toUInt());
            std::vector<uint32_t> wanted;
            for (const auto& [id, t] : hosts) wanted.push_back(id);
            if (!host_->count() || listed != wanted) {
                host_->clear();
                host_->addItem("All ships and bases", 0u);
                for (const auto& [id, t] : hosts) host_->addItem(QString::fromUtf8(t->label), id);
            }
            host_->setCurrentIndex(std::max(0, host_->findData(keep)));
            pick_.reset();
        }
        const uint32_t only = host_->currentData().toUInt();
        const auto host = hosts.find(only);
        QString about;
        if (host != hosts.end()) {
            const TrackState& t = *host->second;
            about = QString("%1 of %2 places taken, %3 helicopter spot%4").arg(t.air_aboard).arg(t.air_capacity).arg(t.helicopter_spots).arg(t.helicopter_spots == 1 ? "" : "s");
            if (t.runway_m > 0.0f) about += QString(", runway %1 m").arg(t.runway_m, 0, 'f', 0);
            if (t.runway_cuts) about += QString(" in one piece\nRunways cut in %1 place%2, the next filled in %3 h %4 min").arg(t.runway_cuts).arg(t.runway_cuts == 1 ? "" : "s").arg(static_cast<int>(t.runway_repair_sec) / 3600).arg(static_cast<int>(t.runway_repair_sec) / 60 % 60); // GR-117.
            if (t.catapults) about += QString(", %1 catapult%2").arg(t.catapults).arg(t.catapults == 1 ? "" : "s");
            if (t.catapults || t.arresting_gear) { // GR-057.
                about += QString("\nWind over the deck %1 kt, %2 needed").arg(t.deck_wind_kts, 0, 'f', 0).arg(air::DECK_WIND_KTS, 0, 'f', 0);
                about += picture_.wind_from_deg < 0.0f ? QString(". Calm") : QString(". Wind from %1°, %2 kt").arg(picture_.wind_from_deg, 3, 'f', 0, QChar('0')).arg(picture_.wind_kts, 0, 'f', 0);
                if (t.steers_for_flying) about += ". Steers for flying";
            }
        }
        about_->setText(about);
        about_->setVisible(!about.isEmpty());

        struct Row { uint64_t id; bool flying, prepared, patrol; QString cells[5]; };
        std::vector<Row> rows;
        const auto name_of = [&](uint32_t id) { const auto it = hosts.find(id); return it == hosts.end() ? QString("—") : QString::fromUtf8(it->second->label); };
        for (const auto& a : picture_.aircraft) {
            if (only && a.host_id != only) continue;
            const auto status = static_cast<air::Status>(a.status);
            QString text = air::status_name(status), time;
            if (a.launch_ordered && status != air::Status::Launching) text += ", to launch";
            if (!a.host_ready) text = "no flying: ship or base damaged";
            else if (status == air::Status::Parked) text += a.armed ? ", armed" : "";
            if (a.launch_ordered && status == air::Status::Launching && a.risk_pct) text = QString("waits: %1% risk in this sea").arg(a.risk_pct);
            else if (a.waits_for_wind && a.host_ready) text = "waits for wind over the deck";
            if (status == air::Status::Ready) time = "stands down in " + time_text(a.minutes);
            else if (status == air::Status::Parked) time = "can be ready in " + time_text(a.minutes);
            else if (status != air::Status::Launching) time = "ready in " + time_text(a.minutes);
            text += patrol_text(a.patrol);
            rows.push_back({a.id, false, a.launch_ordered || status >= air::Status::Arming, a.patrol.guide != 0, {QString::fromUtf8(a.name), QString::fromUtf8(a.class_name), name_of(a.host_id), text, time}});
        }
        for (size_t i = 0; i < picture_.track_count; ++i) {
            const auto& t = picture_.tracks[i];
            if (t.solution != ContactSolution::Exact || !t.has_flight || (only && t.home_id != only && t.returning_to != only)) continue;
            rows.push_back({t.id, true, false, t.patrol.guide != 0, {QString::fromUtf8(t.label), QString::fromUtf8(t.class_name), "in the air",
                (t.returning_to ? "returning to " + name_of(t.returning_to) : t.refuel_from ? "refuelling from " + name_of(t.refuel_from) : QString("airborne")) + patrol_text(t.patrol),
                QString("fuel %1%, %2").arg(t.fuel_pct, 0, 'f', 0).arg(time_text(t.endurance_min))}});
        }
        // The same rows as before keep their selection.
        bool same = table_->rowCount() == static_cast<int>(rows.size());
        for (int r = 0; same && r < table_->rowCount(); ++r) same = table_->item(r, 0) && table_->item(r, 0)->data(Qt::UserRole).toULongLong() == rows[static_cast<size_t>(r)].id;
        std::vector<uint64_t> selected;
        if (!same) for (const auto* item : table_->selectedItems()) if (item->column() == 0) selected.push_back(item->data(Qt::UserRole).toULongLong());
        const QSignalBlocker block(table_);
        if (!same) { table_->clearSelection(); table_->setRowCount(static_cast<int>(rows.size())); }
        for (int r = 0; r < table_->rowCount(); ++r) {
            const Row& row = rows[static_cast<size_t>(r)];
            for (int c = 0; c < 5; ++c) {
                auto* item = table_->item(r, c);
                if (!item) table_->setItem(r, c, item = new QTableWidgetItem);
                if (item->text() != row.cells[c]) item->setText(row.cells[c]);
            }
            auto* first = table_->item(r, 0);
            first->setData(Qt::UserRole, static_cast<qulonglong>(row.id));
            first->setData(Flying, row.flying);
            first->setData(Prepared, row.prepared);
            first->setData(OnPatrol, row.patrol);
            if (!same && std::find(selected.begin(), selected.end(), row.id) != selected.end())
                for (int c = 0; c < 5; ++c) table_->item(r, c)->setSelected(true);
        }
        enable();
    }

    void enable() {
        bool deck = false, flying = false, prepared = false, patrolling = false;
        for (const auto* item : table_->selectedItems()) {
            if (item->column() != 0) continue;
            (item->data(Flying).toBool() ? flying : deck) = true;
            prepared |= item->data(Prepared).toBool();
            patrolling |= item->data(OnPatrol).toBool();
        }
        prepare_->setEnabled(canOrder_ && deck);
        launch_->setEnabled(canOrder_ && deck);
        stand_->setEnabled(canOrder_ && prepared);
        return_->setEnabled(canOrder_ && flying);
        patrol_->setEnabled(canOrder_ && (deck || flying));
        endPatrol_->setEnabled(canOrder_ && patrolling);
    }

    void send(AirOrder what) {
        if (!order) return;
        for (const auto* item : table_->selectedItems())
            if (item->column() == 0 && item->data(Flying).toBool() == (what == AirOrder::Return))
                order(item->data(Qt::UserRole).toUInt(), what, risk_->isChecked(), 0);
    }

    SnapshotPacket picture_;
    bool canOrder_ = false;
    std::optional<uint32_t> pick_;
    QComboBox* host_ = nullptr;
    QLabel* about_ = nullptr;
    QTableWidget* table_ = nullptr;
    QCheckBox* risk_ = nullptr;
    QPushButton *prepare_ = nullptr, *launch_ = nullptr, *stand_ = nullptr, *return_ = nullptr, *patrol_ = nullptr, *endPatrol_ = nullptr;
};
