#include "StaffMessagePanel.hpp"
#include "Theme.hpp"

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace {
constexpr int MaxCards = 4, ThreatOverMs = 3000;
constexpr int FrameWidth = 6, FrameHeight = 2; // Borders in card_style().
struct Style { const char* color; int seconds; };
Style style_for(staff::AlertKind kind) {
    switch (kind) {
        case staff::AlertKind::IncomingMissile: return {"#ff4b4b", 30};
        case staff::AlertKind::OwnDamage: return {"#ff4b4b", 30};
        case staff::AlertKind::WeaponResult: return {"#50dc80", 15};
        case staff::AlertKind::OrderRejected: return {"#d29922", 10};
        case staff::AlertKind::Notice:
        case staff::AlertKind::NewContact: break;
    }
    return {"#ffe267", 15};
}

QString card_style(const QString& stripe) {
    return theme::styled(
        "#StaffCard { background: @window; border: 1px solid @border; border-left: 5px solid " + stripe + "; }"
        "QLabel { color: @text; }"
        "QPushButton { background: @raised; color: @text; border: 1px solid @border; padding: 2px 9px; }"
        "QPushButton:hover { border-color: @accent; }");
}
}

StaffMessagePanel::StaffMessagePanel(QWidget* map) : QWidget(map) {
    layout_ = new QVBoxLayout(this);
    layout_->setContentsMargins(0, 0, 0, 0);
    layout_->setSpacing(4);
    map->installEventFilter(this);
    hide();
}

void StaffMessagePanel::refreshTheme() {
    for (QFrame* card : cards_) card->setStyleSheet(card_style(card->property("stripe").toString()));
}

void StaffMessagePanel::post(const staff::Alert& alert) {
    const Style style = style_for(alert.kind);
    const QString message = QString::fromStdString(alert.text);
    const QString key = QString::fromStdString(alert.key);
    for (QFrame* card : cards_)
        if (!key.isEmpty() && card->property("key").toString() == key) return; // updateThreats() keeps it current.
    // A salvo reports each hit separately: count repeats on one card.
    for (QFrame* card : cards_) {
        if (card->property("message").toString() != message) continue;
        const int count = card->property("count").toInt() + 1;
        card->setProperty("count", count);
        card->findChild<QLabel*>()->setText(QString("%1  (×%2)").arg(message).arg(count));
        card->findChild<QTimer*>()->start();
        place();
        return;
    }
    auto* card = new QFrame(this);
    card->setObjectName("StaffCard");
    card->setProperty("message", message);
    card->setProperty("count", 1);
    card->setProperty("key", key);
    card->setProperty("track", QVariant::fromValue<qulonglong>(alert.track_id));
    card->setProperty("stripe", QString::fromLatin1(style.color));
    card->setStyleSheet(card_style(QString::fromLatin1(style.color)));
    auto* row = new QHBoxLayout(card);
    row->setContentsMargins(9, 5, 6, 5);
    auto* text = new QLabel(message, card);
    text->setTextFormat(Qt::PlainText); // Contains names received from the server.
    text->setWordWrap(true);
    row->addWidget(text, 1);
    if (alert.track_id) {
        auto* show = new QPushButton("Show", card);
        show->setFocusPolicy(Qt::NoFocus);
        connect(show, &QPushButton::clicked, this, [this, card] {
            const uint64_t id = card->property("track").toULongLong(); // The first to arrive changes.
            remove(card);
            emit showRequested(id);
        });
        row->addWidget(show);
    }
    auto* dismiss = new QPushButton("Dismiss", card);
    dismiss->setFocusPolicy(Qt::NoFocus);
    connect(dismiss, &QPushButton::clicked, this, [this, card] { remove(card); });
    row->addWidget(dismiss);

    layout_->insertWidget(0, card);
    cards_.prepend(card);
    while (cards_.size() > MaxCards) {
        QFrame* oldest = cards_.last();
        for (QFrame* other : cards_)
            if (other != card && other->property("key").toString().isEmpty()) oldest = other; // Threats stay longest.
        remove(oldest);
    }
    auto* expiry = new QTimer(card);
    expiry->setSingleShot(true);
    connect(expiry, &QTimer::timeout, this, [this, card] { remove(card); });
    expiry->start(style.seconds * 1000);
    card->show();
    show();
    place();
}

void StaffMessagePanel::updateThreats(const std::vector<staff::Alert>& threats) {
    bool changed = false;
    for (QFrame* card : cards_) {
        const std::string key = card->property("key").toString().toStdString();
        if (key.empty()) continue;
        auto* expiry = card->findChild<QTimer*>();
        const auto threat = std::find_if(threats.begin(), threats.end(), [&](const staff::Alert& t) { return t.key == key; });
        if (threat == threats.end()) {
            if (expiry->interval() != ThreatOverMs) expiry->start(ThreatOverMs);
            continue;
        }
        expiry->start(style_for(threat->kind).seconds * 1000);
        card->setProperty("track", QVariant::fromValue<qulonglong>(threat->track_id));
        const QString text = QString::fromStdString(threat->text);
        if (card->property("message").toString() == text) continue;
        card->setProperty("message", text);
        card->findChild<QLabel*>()->setText(text);
        changed = true;
    }
    if (changed) place();
}

void StaffMessagePanel::remove(QFrame* card) {
    if (!cards_.removeOne(card)) return;
    layout_->removeWidget(card);
    card->hide();
    card->deleteLater(); // Also stops its timer.
    if (cards_.isEmpty()) hide();
    else place();
}

void StaffMessagePanel::clear() {
    while (!cards_.isEmpty()) remove(cards_.last());
}

bool StaffMessagePanel::dismissNewest() {
    if (cards_.isEmpty()) return false;
    remove(cards_.first());
    return true;
}

bool StaffMessagePanel::eventFilter(QObject* watched, QEvent* event) {
    if (watched == parentWidget() && event->type() == QEvent::Resize) place();
    return QWidget::eventFilter(watched, event);
}

void StaffMessagePanel::place() {
    const int width = qMin(460, parentWidget()->width() - 40);
    // Measured here: the layout keeps the old height when a text needs another line.
    int height = 0;
    for (QFrame* card : cards_) {
        card->layout()->invalidate();
        card->setFixedHeight(card->layout()->heightForWidth(width - FrameWidth) + FrameHeight);
        height += card->height() + (height ? layout_->spacing() : 0);
    }
    setGeometry((parentWidget()->width() - width) / 2, 26, width, height);
    raise();
}
