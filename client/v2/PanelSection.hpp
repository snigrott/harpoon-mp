#pragma once
#include <QCloseEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QScreen>
#include <QSettings>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>

// One fold-out part of the unit card. Its title shows a short summary, so that a
// closed section still tells the essentials. It can also be popped out into a
// window of its own; closing that window puts it back. The state is remembered.
class PanelSection : public QWidget {
    Q_OBJECT
public:
    PanelSection(const QString& key, const QString& title, QWidget* content, bool open, QWidget* parent)
        : QWidget(parent), key_(key), title_(title), content_(content) {
        layout_ = new QVBoxLayout(this);
        layout_->setContentsMargins(0, 0, 0, 0);
        layout_->setSpacing(0);
        auto* bar = new QFrame(this);
        bar->setObjectName("SectionBar");
        auto* row = new QHBoxLayout(bar);
        row->setContentsMargins(0, 0, 4, 0);
        row->setSpacing(4);
        toggle_ = new QToolButton(bar);
        toggle_->setObjectName("SectionToggle");
        toggle_->setText(title);
        toggle_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        toggle_->setCheckable(true);
        row->addWidget(toggle_);
        summary_ = new QLabel(bar);
        summary_->setObjectName("SectionSummary");
        summary_->setTextFormat(Qt::PlainText);
        summary_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(summary_, 1);
        popOut_ = new QToolButton(bar);
        popOut_->setObjectName("SectionPopOut");
        popOut_->setAccessibleName("Pop out " + title);
        popOut_->setToolTip("Open " + title + " in its own window");
        row->addWidget(popOut_);
        layout_->addWidget(bar);
        content->setParent(this);
        layout_->addWidget(content);
        connect(toggle_, &QToolButton::toggled, this, [this](bool on) { setOpen(on); });
        connect(popOut_, &QToolButton::clicked, this, [this] { window_ ? putBack() : popOut(); });
        const QSettings settings("Harpoon MP", "Client");
        setOpen(settings.value(setting("open"), open).toBool());
        refreshIcons();
    }

    void setSummary(const QString& text) { if (summary_->text() != text) summary_->setText(text); }

    // Brings the section into use wherever it is.
    void reveal() {
        if (window_) { window_->show(); window_->raise(); window_->activateWindow(); }
        else setOpen(true);
    }
    bool isPoppedOut() const { return window_ != nullptr; }
    QWidget* content() const { return content_; }

    // Popped-out sections of the last session. Call once the main window shows.
    void restoreWindow() {
        const QByteArray geometry = QSettings("Harpoon MP", "Client").value(setting("window")).toByteArray();
        if (geometry.isEmpty() || window_) return;
        popOut();
        window_->restoreGeometry(geometry);
    }
    void saveWindow() const {
        QSettings("Harpoon MP", "Client").setValue(setting("window"), window_ ? window_->saveGeometry() : QByteArray{});
    }
    void setWindowShown(bool shown) { if (window_) window_->setVisible(shown); }

    void putBack() {
        if (!window_) return;
        QWidget* window = window_;
        window_ = nullptr;
        window->removeEventFilter(this);
        layout_->addWidget(content_);
        content_->setVisible(toggle_->isChecked());
        toggle_->setEnabled(true);
        popOut_->setToolTip("Open " + title_ + " in its own window");
        refreshIcons();
        window->hide();
        window->deleteLater();
    }

    void refreshIcons() {
        toggle_->setArrowType(toggle_->isChecked() && !window_ ? Qt::DownArrow : Qt::RightArrow);
        popOut_->setIcon(style()->standardIcon(QStyle::SP_TitleBarNormalButton, nullptr, this));
    }

protected:
    void changeEvent(QEvent* event) override {
        if (event->type() == QEvent::StyleChange && popOut_) refreshIcons(); // Another theme.
        QWidget::changeEvent(event);
    }
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == window_ && event->type() == QEvent::Close) {
            event->ignore();
            putBack();
            return true;
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    QString setting(const char* name) const { return "card/" + key_ + "/" + name; }

    void setOpen(bool open) {
        if (toggle_->isChecked() != open) { toggle_->setChecked(open); return; } // Comes back here.
        if (!window_) content_->setVisible(open);
        refreshIcons();
        QSettings("Harpoon MP", "Client").setValue(setting("open"), open);
    }

    void popOut() {
        window_ = new QWidget(window(), Qt::Tool);
        window_->setWindowTitle(title_);
        window_->installEventFilter(this);
        auto* box = new QVBoxLayout(window_);
        box->addWidget(content_);
        content_->show();
        toggle_->setEnabled(false);
        popOut_->setToolTip("Put " + title_ + " back");
        window_->resize(std::max(360, width()), std::max(200, window_->sizeHint().height()));
        // Beside the card, over the map, and wholly on the screen.
        const QRect area = screen()->availableGeometry().adjusted(0, 0, -20, -50);
        const QPoint at = mapToGlobal(QPoint(0, 0)) - QPoint(window_->width() + 40, 0);
        window_->move(std::max(area.left(), std::min(at.x(), area.right() - window_->width())),
                      std::max(area.top(), std::min(at.y(), area.bottom() - window_->height())));
        refreshIcons();
        window_->show();
    }

    QString key_, title_;
    QWidget* content_{nullptr};
    QVBoxLayout* layout_{nullptr};
    QToolButton* toggle_{nullptr};
    QToolButton* popOut_{nullptr};
    QLabel* summary_{nullptr};
    QPointer<QWidget> window_;
};
