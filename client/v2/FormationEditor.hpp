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
class QTableWidget;
class FormationGrid;

// GR-089: who keeps which place around the guide. Drag a unit on the grid, or select it in the
// list and click its place; Execute sends the orders.
class FormationEditor final : public QDialog {
public:
    using Send = std::function<bool(const CommandPacket&)>;
    FormationEditor(Send send, QWidget* parent);
    void open(const SnapshotPacket& snapshot, uint64_t guide, const std::vector<uint64_t>& units, bool canCommand);
    void update(const SnapshotPacket& snapshot, bool canCommand);

private:
    friend class FormationGrid;
    struct Member { TrackState unit; std::optional<formation::Place> wanted; }; // Wanted: moved here, not ordered yet.
    void setGuide(uint64_t id);
    void refresh();
    void place(uint64_t id, const formation::Place& p);
    void execute();
    void leave();
    bool relative() const;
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
    QCheckBox* turns_{};
    QTableWidget* table_{};
    QPushButton *execute_{}, *leave_{};
    QLabel* note_{};
    SnapshotPacket snapshot_{};
};
