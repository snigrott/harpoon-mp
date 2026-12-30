#pragma once
#include "Formation.hpp"
#include <QDialog>
#include <functional>
#include <map>
#include <optional>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;
class FormationGrid;

// GR-089: who keeps which place around the guide. Drag a unit on the grid, or select it in the
// list and click its place; Execute sends the orders.
class FormationEditor final : public QDialog {
public:
    using Send = std::function<bool(const CommandPacket&)>;
    // Planning: for a scenario, before the game. Nobody is under way yet, and they may start in their places.
    FormationEditor(Send send, QWidget* parent, bool planning = false);
    bool startsInPlace() const;
    void open(const SnapshotPacket& snapshot, uint64_t guide, const std::vector<uint64_t>& units, bool canCommand);
    void update(const SnapshotPacket& snapshot, bool canCommand);

private:
    friend class FormationGrid;
    struct Member { TrackState unit; std::optional<formation::Place> wanted; }; // Wanted: moved here, not ordered yet.
    void setGuide(uint64_t id);
    void refresh();
    void place(uint64_t id, const formation::Place& p);
    void execute();
    void formScreen();
    void leave();
    bool relative() const;
    double off(const Member& member) const; // From its place, in miles.
    bool pending(const Member& member) const;
    formation::Place shownPlace(const Member& member) const;
    uint64_t selected() const;
    void select(uint64_t id);

    Send send_;
    std::vector<uint64_t> chosen_; // Empty: everybody near the guide.
    std::map<uint64_t, Member> members_;
    std::optional<TrackState> guide_;
    uint64_t guideId_{0};
    bool canCommand_{false}, filling_{false};
    FormationGrid* grid_{};
    QComboBox *guides_{}, *scale_{};
    bool planning_{false};
    QCheckBox *turns_{}, *inPlace_{};
    QTableWidget* table_{};
    QPushButton *execute_{}, *leave_{};
    QLabel* note_{};
    QSpinBox* facing_{};
    QPushButton* screen_{};
    QString screened_;          // What Form a Screen proposed, until it is ordered.
    bool ownScale_{false};      // The player chose the rings.
    SnapshotPacket snapshot_{};
};
