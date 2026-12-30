#pragma once

// GR-077. The place of a picture: an inset frame that is always there and always the same
// size. Clicking the picture opens the file itself.
#include "PictureFile.hpp"
#include <QDesktopServices>
#include <QFileInfo>
#include <QLabel>
#include <QMouseEvent>
#include <QPixmap>
#include <QUrl>

class ContactPicture : public QLabel {
public:
    explicit ContactPicture(QWidget* parent = nullptr) : QLabel(parent) {
        setObjectName("contactPicture");
        setStyleSheet("#contactPicture { border: 2px solid; border-color: rgba(0,0,0,150) rgba(255,255,255,60) rgba(255,255,255,60) rgba(0,0,0,150); background: palette(base); }");
        setFixedSize(PICTURE_FRAME + QSize(4, 4)); // With the border.
        setAlignment(Qt::AlignCenter);
        setTextFormat(Qt::PlainText);
    }
    // Nothing is selected: only the frame.
    void showNothing() { reset(); }
    // An empty path, or a file that cannot be read, says so.
    void showPicture(const QString& path) {
        reset();
        const QImage picture = path.isEmpty() ? QImage() : framed_picture(read_picture(path), devicePixelRatioF());
        if (picture.isNull()) { setText("No Image Available"); return; }
        setPixmap(QPixmap::fromImage(picture));
        file_ = path;
        setCursor(Qt::PointingHandCursor);
        setToolTip(QFileInfo(path).fileName() + "\nClick to open the full picture");
    }
    const QString& file() const { return file_; }

protected:
    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && !file_.isEmpty() && rect().contains(event->position().toPoint()))
            QDesktopServices::openUrl(QUrl::fromLocalFile(file_));
        else QLabel::mouseReleaseEvent(event);
    }

private:
    void reset() { clear(); file_.clear(); setToolTip({}); unsetCursor(); }
    QString file_;
};
