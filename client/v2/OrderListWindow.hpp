#pragma once
// GR-066: what this side has ordered and what became of it. Filled by the server.
#include "order_log.hpp"

#include <QDialog>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QVBoxLayout>
#include <map>
#include <nlohmann/json.hpp>

class OrderListWindow : public QDialog {
public:
    explicit OrderListWindow(QWidget* parent) : QDialog(parent) {
        setWindowTitle("Orders Given");
        resize(720, 420);
        auto* layout = new QVBoxLayout(this);
        auto* note = new QLabel("The latest orders are at the top. Weapons and decoys wait until time runs.", this);
        note->setWordWrap(true);
        layout->addWidget(note);
        table_ = new QTableWidget(0, 7, this);
        table_->setObjectName("OrderTable");
        table_->setHorizontalHeaderLabels({"No.", "Time", "By", "Unit", "Order", "Status", "Answer"});
        table_->verticalHeader()->setVisible(false);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setSelectionBehavior(QAbstractItemView::SelectRows);
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table_->horizontalHeader()->setStretchLastSection(true);
        layout->addWidget(table_, 1);
    }

    void clear() { orders_.clear(); table_->setRowCount(0); }

    void take(const nlohmann::json& orders) {
        if (!orders.is_array()) return;
        for (const auto& o : orders) {
            if (!o.is_object() || !o.contains("id") || !o["id"].is_number_unsigned()) continue;
            const auto word = [&](const char* key) { return o.contains(key) && o[key].is_string() ? QString::fromStdString(o[key].get<std::string>()) : QString(); };
            const double time = o.contains("time") && o["time"].is_number() ? o["time"].get<double>() : 0.0;
            const int status = o.contains("status") && o["status"].is_number_integer() ? std::clamp(o["status"].get<int>(), 0, 2) : 0;
            orders_[o["id"].get<uint64_t>()] = {QString("T+%1").arg(time, 0, 'f', 0), word("by"), word("unit"), word("order"),
                order_log::name(static_cast<order_log::Status>(status)), word("result")};
        }
        while (orders_.size() > order_log::Log::LIMIT) orders_.erase(orders_.begin());
        table_->setRowCount(static_cast<int>(orders_.size()));
        int row = 0;
        for (auto order = orders_.rbegin(); order != orders_.rend(); ++order, ++row) {
            set(row, 0, QString::number(order->first));
            for (int i = 0; i < 6; ++i) set(row, i + 1, order->second[static_cast<size_t>(i)]);
        }
    }

private:
    void set(int row, int column, const QString& text) {
        if (auto* item = table_->item(row, column)) { if (item->text() != text) item->setText(text); }
        else table_->setItem(row, column, new QTableWidgetItem(text));
    }
    std::map<uint64_t, std::array<QString, 6>> orders_;
    QTableWidget* table_{nullptr};
};
