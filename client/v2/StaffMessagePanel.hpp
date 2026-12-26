#pragma once
#include "StaffPicture.hpp"

#include <QList>
#include <QWidget>

class QFrame;
class QVBoxLayout;

// Staff messages shown over the top of the map. They never block play or take
// keyboard focus: the simulation is shared, so nothing may wait for one player.
class StaffMessagePanel final : public QWidget {
    Q_OBJECT
public:
    explicit StaffMessagePanel(QWidget* map);
    void post(const staff::Alert& alert);
    // Keeps the threat cards current. A dismissed one stays away until the next
    // new threat, and one whose threat is over soon goes.
    void updateThreats(const std::vector<staff::Alert>& threats);
    void refreshTheme(); // Recolors the messages already shown.
    void clear();
    bool dismissNewest(); // False when no message was showing.

signals:
    void showRequested(uint64_t trackId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void remove(QFrame* card);
    void place();
    QVBoxLayout* layout_{nullptr};
    QList<QFrame*> cards_{}; // Newest first.
};
