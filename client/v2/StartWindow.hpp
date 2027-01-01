#pragma once

#include "LocalServer.hpp"
#include "public_address.hpp"
#include "protocol.hpp"
#include <QTimer>
#include <QWidget>
#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
#include <vector>

class MainWindow;
namespace saved_games { struct Game; } // Its header does not go with the words that Qt defines.
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTextBrowser;
class QTreeWidget;
class ScenarioEditor;
class DatabaseEditor;
class ScenarioList;

// The first window: choose a scenario and a side and start the game on this
// computer, join one elsewhere, or edit scenarios. It stays in charge of the server
// it started until the program ends.
class StartWindow final : public QWidget {
    Q_OBJECT
public:
    // root: the game's files, empty when they were not found.
    explicit StartWindow(std::filesystem::path root, QWidget* parent = nullptr);
    void openJoin(const QString& address); // Shows Join a Game, with this address unless it is empty.
    ~StartWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    QWidget* buildNewGame();
    QWidget* buildJoin();
    QWidget* buildSaved(); // GR-063.
    void readSaved();
    void showSaved();
    void resumeGame();
    void deleteSaved();
    const saved_games::Game* saved() const;
    void showPage(int page);
    void readScenarios(const QString& wanted);
    const nlohmann::json* scenario() const;
    void showScenario();
    void chooseSide(Side side);
    void makeHunt(int task);
    void openEditor(const QString& file);
    void startGame();
    void joinGame();
    void findOwnAddress();
    void showOwnAddress();
    void setAddress(const QString& text);
    QString address() const; // With the port if it is not the usual one.
    void leaveGame();
    void connectGame(Side side, const QString& host);
    void setBusy(const QString& text); // Empty: not busy.
    void giveUp(const QString& why);
    void save();
    void setSimple(bool simple); // Simple Controls: without the editors and test tools.

    enum Page { NewGame, Saved, Join };
    std::filesystem::path root_;
    nlohmann::json scenarios_ = nlohmann::json::array();
    Side side_{Side::Blue};       // Shown.
    Side wantedSide_{Side::Blue}; // Asked for; not every scenario has units for it.
    LocalServer server_;
    std::unique_ptr<MainWindow> game_; // Goes before the server.
    QTimer answer_;
    bool busy_{false};
    bool nameEdited_{false}, joinEdited_{false};
    QString localEndpoint_; // Exact address and port of the server we launched.
    QString tried_; // The address being joined; empty for the server of this window.
    ScenarioEditor* editor_{nullptr};
    DatabaseEditor* database_{nullptr};

    std::vector<saved_games::Game> games_;
    QTreeWidget* savedList_{nullptr};
    QTextBrowser* savedAbout_{nullptr};
    QComboBox* savedSide_{nullptr};
    QCheckBox* savedOthers_{nullptr};
    QPushButton *resume_{nullptr}, *deleteSaved_{nullptr};
    QStackedWidget* pages_{nullptr};
    std::vector<QWidget*> advancedOnly_{};
    QComboBox* controls_{nullptr};
    QPushButton* pageButtons_[3]{};
    QLineEdit* search_{nullptr};
    ScenarioList* list_{nullptr};
    QTextBrowser* about_{nullptr};
    QPushButton* sides_[3]{};       // In the order of SIDES.
    QComboBox* limit_{nullptr};     // GR-112.
    QComboBox* styles_[2]{};        // GR-104: BLUE and RED.
    nlohmann::json playStyles_ = nlohmann::json::array();
    void keep(const char* key, const QVariant& now, const QVariant& usual) const;
    QLabel* briefingTitle_{nullptr};
    QTextBrowser* briefing_{nullptr};
    QCheckBox *computer_{nullptr}, *others_{nullptr}, *lobby_{nullptr}, *debug_{nullptr}, *turns_{nullptr};
    QLineEdit *name_{nullptr}, *joinName_{nullptr}; // GR-067: the same name on both pages.
    QComboBox *turnLength_{nullptr}, *turnDeadline_{nullptr}, *turnMissed_{nullptr};
    QPushButton *start_{nullptr}, *edit_{nullptr}, *join_{nullptr}, *cancel_{nullptr};
    QLineEdit* host_{nullptr};
    QSpinBox* port_{nullptr};
    public_address::Finder finder_;
    QTimer finding_;
    std::string local_;
    QString ownAddress_, ownName_; // This computer: "192.168.1.20:28150", and without the port.
    QLabel *ownHere_{nullptr}, *ownJoin_{nullptr};
    QPushButton *copyHere_{nullptr}, *copyJoin_{nullptr}, *useOwn_{nullptr};
    QComboBox* joinSide_{nullptr};
    QLabel* status_{nullptr};
};
