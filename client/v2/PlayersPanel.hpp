#pragma once

#include "chat.hpp"
#include <QFrame>
#include <QTimer>
#include <QWidget>
#include <deque>
#include <functional>
#include <nlohmann/json.hpp>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;

// GR-101: who plays, the lobby and the chat.
class PlayersPanel final : public QWidget {
    Q_OBJECT
public:
    explicit PlayersPanel(QWidget* parent = nullptr);

    struct Player { QString name, side; bool ready = false, host = false; };
    struct State {
        std::vector<Player> players;
        QStringList addresses; // Where others can join. Only the host is told.
        QString you, side, paused; // Who has paused the game, if anybody.
        bool host = false, lobby = false, turns = false, connected = false;
        QStringList mates() const; // The others of this side.
    };
    static State read(const nlohmann::json& list, const QString& side);

    void show(const State& state);
    void add(const chat::Line& line);
    void clearChat();
    void setStyles(const QString& styles); // GR-104.
    void write(); // Puts the cursor into the line.

    std::function<void(const QString& text, bool toAll)> say;
    std::function<void(LobbyAction action, const QString& name)> act;
    std::function<void()> chooseScenario;

private:
    void send();
    QString chosen() const;
    State state_;
    QLabel *status_{nullptr}, *addresses_{nullptr}, *styles_{nullptr};
    QTreeWidget* list_{nullptr};
    QPushButton *ready_{nullptr}, *start_{nullptr}, *pause_{nullptr}, *scenario_{nullptr}, *remove_{nullptr};
    QPlainTextEdit* history_{nullptr};
    QComboBox* to_{nullptr};
    QLineEdit* line_{nullptr};
};

// GR-101: a teammate wants a unit of this player. It lies over the map, stops nothing and does
// not take the keyboard. Who does not answer in time gives the unit up.
class TakeoverRequest final : public QFrame {
    Q_OBJECT
public:
    TakeoverRequest(QWidget* map, std::function<void(uint32_t id, bool yes)> answer);
    struct Ask { uint32_t id = 0; QString from, units; double left = 0.0; };
    void show(const std::vector<Ask>& asks); // Those for this player. The first is shown.
    void refreshTheme();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void refresh();
    void place();
    void reply(bool yes);
    struct Open { Ask ask; qint64 until = 0; };
    std::deque<Open> open_;
    QTimer clock_;
    QLabel* text_{nullptr};
    QPushButton *yes_{nullptr}, *no_{nullptr};
    std::function<void(uint32_t, bool)> answer_;
};
