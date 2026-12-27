#pragma once
// GR-050: every aircraft of the player's side, on deck and in the air, and the orders
// for it. Stays open beside the map; the server does all the work.
#include "game_air_operations.hpp"
#include "protocol.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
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
    std::function<void(uint64_t)> chosen; // An aircraft in the air was double-clicked.

    explicit AirOperationsWindow(QWidget* parent) : QDialog(parent) {
        setWindowTitle("Air Operations");
        resize(760, 460);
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
            if (t.catapults) about += QString(", %1 catapult%2").arg(t.catapults).arg(t.catapults == 1 ? "" : "s");
            if (t.catapults || t.arresting_gear) { // GR-057.
                about += QString("\nWind over the deck %1 kt, %2 needed").arg(t.deck_wind_kts, 0, 'f', 0).arg(air::DECK_WIND_KTS, 0, 'f', 0);
                about += picture_.wind_from_deg < 0.0f ? QString(". Calm") : QString(". Wind from %1°, %2 kt").arg(picture_.wind_from_deg, 3, 'f', 0, QChar('0')).arg(picture_.wind_kts, 0, 'f', 0);
                if (t.steers_for_flying) about += ". Steers for flying";
            }
        }
        about_->setText(about);
        about_->setVisible(!about.isEmpty());

        struct Row { uint64_t id; bool flying, prepared; QString cells[5]; };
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
            rows.push_back({a.id, false, a.launch_ordered || status >= air::Status::Arming, {QString::fromUtf8(a.name), QString::fromUtf8(a.class_name), name_of(a.host_id), text, time}});
        }
        for (size_t i = 0; i < picture_.track_count; ++i) {
            const auto& t = picture_.tracks[i];
            if (t.solution != ContactSolution::Exact || !t.has_flight || (only && t.home_id != only && t.returning_to != only)) continue;
            rows.push_back({t.id, true, false, {QString::fromUtf8(t.label), QString::fromUtf8(t.class_name), "in the air",
                t.returning_to ? "returning to " + name_of(t.returning_to) : t.refuel_from ? "refuelling from " + name_of(t.refuel_from) : QString("airborne"),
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
            if (!same && std::find(selected.begin(), selected.end(), row.id) != selected.end())
                for (int c = 0; c < 5; ++c) table_->item(r, c)->setSelected(true);
        }
        enable();
    }

    void enable() {
        bool deck = false, flying = false, prepared = false;
        for (const auto* item : table_->selectedItems()) {
            if (item->column() != 0) continue;
            (item->data(Flying).toBool() ? flying : deck) = true;
            prepared |= item->data(Prepared).toBool();
        }
        prepare_->setEnabled(canOrder_ && deck);
        launch_->setEnabled(canOrder_ && deck);
        stand_->setEnabled(canOrder_ && prepared);
        return_->setEnabled(canOrder_ && flying);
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
    QPushButton *prepare_ = nullptr, *launch_ = nullptr, *stand_ = nullptr, *return_ = nullptr;
};
