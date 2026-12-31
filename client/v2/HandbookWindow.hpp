#pragma once
// U7: the player's handbook, docs/gameplay, with its links to the rule pages.
#include "Theme.hpp"
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <filesystem>

class HandbookWindow final : public QDialog {
public:
    static constexpr const char* FIRST_PAGE = "docs/gameplay/README.md";
    static bool there(const std::filesystem::path& root) { std::error_code error; return std::filesystem::exists(root / FIRST_PAGE, error); }

    HandbookWindow(const std::filesystem::path& root, QWidget* parent) : QDialog(parent) {
        setWindowTitle("Player's Handbook");
        resize(860, 720);
        auto* column = new QVBoxLayout(this);
        auto* row = new QHBoxLayout;
        auto* contents = new QPushButton("Contents", this);
        auto* back = new QPushButton("Back", this);
        auto* forward = new QPushButton("Forward", this);
        for (auto* button : {contents, back, forward}) { button->setAutoDefault(false); row->addWidget(button); }
        row->addStretch(1);
        column->addLayout(row);
        pages_ = new Pages(this);
        pages_->setOpenExternalLinks(true); // Those to the web.
        column->addWidget(pages_, 1);
        back->setEnabled(false); forward->setEnabled(false);
        connect(back, &QPushButton::clicked, pages_, &QTextBrowser::backward);
        connect(forward, &QPushButton::clicked, pages_, &QTextBrowser::forward);
        connect(pages_, &QTextBrowser::backwardAvailable, back, &QWidget::setEnabled);
        connect(pages_, &QTextBrowser::forwardAvailable, forward, &QWidget::setEnabled);
        const QUrl first = QUrl::fromLocalFile(QDir(QString::fromStdString(root.string())).absoluteFilePath(FIRST_PAGE));
        connect(contents, &QPushButton::clicked, this, [this, first] { pages_->setSource(first); });
        pages_->setSource(first);
    }
    QTextBrowser* pages() const { return pages_; }

private:
    // A link to something that is no page, such as a scenario or a folder, leads nowhere.
    class Pages final : public QTextBrowser {
    public:
        using QTextBrowser::QTextBrowser;
    protected:
        void doSetSource(const QUrl& url, QTextDocument::ResourceType type) override {
            if (url.isLocalFile() && !(QFileInfo(url.toLocalFile()).isFile() && url.path().endsWith(".md"))) return;
            QTextBrowser::doSetSource(url, type);
            document()->setDocumentMargin(14.0);
        }
    };
    Pages* pages_ = nullptr;
};
