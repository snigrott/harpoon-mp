#pragma once
#include "game_clock.hpp"
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QWidget>
#include <functional>
#include <utility>
#include <vector>

// GR-034: one button for each speed of time, the same in every theme. The button of the speed
// asked for is down; what the server says counts, not the click.
class TimeButtons final : public QWidget {
public:
    TimeButtons(std::function<void(int)> request, QWidget* parent) : QWidget(parent) {
        auto* row = new QHBoxLayout(this);
        row->setContentsMargins(4, 2, 4, 2);
        row->setSpacing(2);
        for (const int rate : GameClock::RATES) {
            auto* button = new QToolButton(this);
            button->setObjectName("TimeRate");
            button->setText(QString("%1x").arg(rate));
            button->setCheckable(true);
            button->setFocusPolicy(Qt::NoFocus); // The keys go on working on the map.
            button->setMinimumWidth(38);
            button->setToolTip(rate == 1 ? QString("Real time")
                : QString("One second is %1 seconds of game time; an hour passes in %2 minutes").arg(rate).arg(60 / rate));
            connect(button, &QToolButton::clicked, this, [this, rate, request] {
                mark();
                if (rate != wanted_) request(rate);
            });
            row->addWidget(button);
            buttons_.push_back({rate, button});
        }
        now_ = new QLabel(this);
        now_->setToolTip("Time runs at the slowest speed that a side has asked for");
        now_->hide();
        row->addWidget(now_);
        mark();
    }
    void update(int rate, int wanted) {
        wanted_ = wanted;
        mark();
        now_->setText(QString("now %1x").arg(rate));
        now_->setVisible(rate != wanted);
    }

private:
    void mark() { for (const auto& [rate, button] : buttons_) button->setChecked(rate == wanted_); }
    std::vector<std::pair<int, QToolButton*>> buttons_;
    QLabel* now_;
    int wanted_ = 1;
};
