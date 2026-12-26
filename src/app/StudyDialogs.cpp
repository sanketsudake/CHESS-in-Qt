#include "StudyDialogs.hpp"

#include "BoardScene.hpp"
#include "BoardView.hpp"
#include "GameController.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>

namespace cines {
namespace {

class Preview : public QWidget {
public:
    explicit Preview(const Theme& theme)
        : scene_(controller_)
    {
        scene_.setTheme(theme);
        scene_.setAnimationEnabled(false);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* view = new BoardView(controller_, scene_, this);
        view->setAttribute(Qt::WA_TransparentForMouseEvents);
        view->setFocusPolicy(Qt::NoFocus);
        view->setMinimumSize(280, 280);
        layout->addWidget(view, 1);
        auto* controls = new QHBoxLayout;
        auto* back = new QPushButton(tr("Back"), this);
        auto* next = new QPushButton(tr("Next"), this);
        slider_.setAccessibleName(tr("Move in line"));
        controls->addWidget(back);
        controls->addWidget(&slider_, 1);
        controls->addWidget(next);
        layout->addLayout(controls);
        layout->addWidget(&label_);
        connect(&controller_, &GameController::positionChanged, &scene_, &BoardScene::rebuildPieces);
        connect(back, &QPushButton::clicked, this, [this] { slider_.setValue(slider_.value() - 1); });
        connect(next, &QPushButton::clicked, this, [this] { slider_.setValue(slider_.value() + 1); });
        connect(&slider_, &QSlider::valueChanged, this,
            [this](int value) { controller_.goToPly(static_cast<std::size_t>(value)); });
        connect(&controller_, &GameController::positionChanged, this, [this, back, next] {
            const auto* last = controller_.game().lastMove();
            label_.setText(tr("%1 / %2    %3")
                    .arg(controller_.currentPly())
                    .arg(controller_.history().size())
                    .arg(last ? QString::fromStdString(last->san) : tr("Starting position")));
            back->setEnabled(controller_.currentPly() > 0);
            next->setEnabled(controller_.currentPly() < controller_.history().size());
        });
    }

    void display(const chess::Game& game, std::size_t ply)
    {
        SavedGame state;
        state.study = true;
        state.game = game;
        state.game.goToPly(std::min(ply, game.history().size()));
        const QSignalBlocker block(slider_);
        slider_.setMaximum(static_cast<int>(game.history().size()));
        slider_.setValue(static_cast<int>(state.game.currentPly()));
        controller_.restore(state);
    }
    std::size_t ply() const { return controller_.currentPly(); }

private:
    GameController controller_;
    BoardScene scene_;
    QSlider slider_{Qt::Horizontal};
    QLabel label_;
};

class StudyWindow : public QDialog {
public:
    StudyWindow(QWidget* parent, const Theme& theme, const QString& title, const QString& action)
        : QDialog(parent)
        , preview(theme)
    {
        setWindowTitle(title);
        resize(850, 520);
        auto* layout = new QHBoxLayout(this);
        layout->addWidget(&preview, 5);
        auto* panel = new QVBoxLayout;
        panel->addLayout(&content, 1);
        status.setTextFormat(Qt::PlainText);
        status.setWordWrap(true);
        panel->addWidget(&status);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
        apply = buttons->addButton(action, QDialogButtonBox::AcceptRole);
        apply->setEnabled(false);
        panel->addWidget(buttons);
        layout->addLayout(panel, 4);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    }
    Preview preview;
    QVBoxLayout content;
    QLabel status;
    QPushButton* apply;
};
} // namespace

std::optional<SavedGame> editStudy(QWidget* parent, const Theme& theme, const QString& pgn, std::size_t ply)
{
    StudyWindow dialog(parent, theme, QObject::tr("Study editor"), QObject::tr("Open edited copy"));
    QComboBox choose;
    choose.setObjectName(QStringLiteral("studyLine"));
    choose.setAccessibleName(QObject::tr("Line to preview"));
    choose.setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    choose.setMinimumContentsLength(20);
    QPlainTextEdit editor(pgn);
    editor.setAccessibleName(QObject::tr("PGN moves, comments and variations"));
    auto* guide = new QLabel(
        QObject::tr("Add notes in braces and alternatives in parentheses after the move they replace."));
    guide->setWordWrap(true);
    auto* check = new QPushButton(QObject::tr("Check and preview"));
    dialog.content.addWidget(&choose);
    dialog.content.addWidget(guide);
    dialog.content.addWidget(&editor, 1);
    auto* tools = new QHBoxLayout;
    for (const auto& label : {QObject::tr("Comment"), QObject::tr("Variation")}) {
        auto* button = new QPushButton(label);
        const bool comment = tools->count() == 0;
        tools->addWidget(button);
        QObject::connect(button, &QPushButton::clicked, &dialog, [&editor, comment] {
            auto cursor = editor.textCursor();
            cursor.insertText(comment ? QStringLiteral(" {}") : QStringLiteral(" ()"));
            cursor.movePosition(QTextCursor::Left);
            editor.setTextCursor(cursor);
            editor.setFocus();
        });
    }
    dialog.content.addLayout(tools);
    check->setObjectName(QStringLiteral("validateStudy"));
    dialog.content.addWidget(check);
    std::optional<SavedGame> result;
    std::vector<StudyLine> lines;
    QObject::connect(&choose, &QComboBox::currentIndexChanged, &dialog, [&](int i) {
        if (i == 0 && result)
            dialog.preview.display(result->game, ply);
        else if (i > 0)
            dialog.preview.display(lines.at(static_cast<std::size_t>(i - 1)).game, 1);
    });
    auto validate = [&] {
        choose.clear();
        QString error;
        result = readPgn(editor.toPlainText(), error, &lines);
        dialog.apply->setEnabled(result.has_value());
        choose.setEnabled(result.has_value());
        if (!result) {
            dialog.status.setText(error);
            return;
        }
        choose.addItem(QObject::tr("Main line"));
        for (const auto& line : lines)
            choose.addItem(QStringLiteral("%1   %2").arg(choose.count()).arg(line.text.left(95)));
        dialog.status.setText(QObject::tr("Half-moves checked on the main line — %1. Variations — %2.")
                .arg(result->game.history().size())
                .arg(lines.size()));
    };
    QObject::connect(check, &QPushButton::clicked, &dialog, validate);
    QObject::connect(&editor, &QPlainTextEdit::textChanged, &dialog, [&] {
        choose.setEnabled(false);
        dialog.apply->setEnabled(false);
        dialog.status.setText(QObject::tr("Check your edits to update the preview."));
    });
    validate();
    editor.moveCursor(QTextCursor::End);
    if (dialog.exec() != QDialog::Accepted || !result)
        return {};
    result->game.goToPly(
        choose.currentIndex() == 0 ? dialog.preview.ply() : std::min(ply, result->game.history().size()));
    return result;
}

std::optional<SavedGame> exploreOpenings(QWidget* parent, const Theme& theme, const chess::Game& game)
{
    StudyWindow dialog(parent, theme, QObject::tr("Opening explorer"), QObject::tr("Study opening"));
    QLineEdit search;
    search.setPlaceholderText(QObject::tr("Search ECO, name or moves"));
    search.setAccessibleName(search.placeholderText());
    QCheckBox filter(QObject::tr("Continue my moves"));
    const auto prefix = playedLine(game);
    filter.setEnabled(!prefix.isEmpty());
    filter.setToolTip(prefix);
    filter.setChecked(!prefix.isEmpty());
    QListWidget list;
    list.setAccessibleName(QObject::tr("Opening lines"));
    list.setUniformItemSizes(true);
    list.setSpacing(2);
    list.setAlternatingRowColors(true);
    list.setTextElideMode(Qt::ElideRight);
    list.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    dialog.content.addWidget(&search);
    dialog.content.addWidget(&filter);
    dialog.content.addWidget(&list, 1);
    auto* moves = new QLabel;
    moves->setWordWrap(true);
    moves->setTextFormat(Qt::PlainText);
    moves->setTextInteractionFlags(Qt::TextSelectableByMouse);
    dialog.content.addWidget(moves);
    std::optional<SavedGame> result;
    for (const auto& row : openings()) {
        auto* item = new QListWidgetItem(row.eco + QStringLiteral("   ") + row.name, &list);
        item->setToolTip(item->text());
    }
    QObject::connect(&list, &QListWidget::currentRowChanged, &dialog, [&](int index) {
        dialog.apply->setEnabled(false);
        result.reset();
        moves->clear();
        if (index < 0)
            return;
        const auto& row = openings().at(index);
        QString error;
        result = readPgn(row.moves, error);
        if (!result) {
            dialog.status.setText(error);
            return;
        }
        moves->setText(row.moves);
        result->headers.insert(QStringLiteral("Event"), row.name);
        dialog.preview.display(result->game, result->game.history().size());
        dialog.apply->setEnabled(true);
    });
    auto update = [&] {
        int first = -1;
        int count = 0;
        const auto query = search.text().simplified();
        const auto start = prefix + QChar(u' ');
        for (int i = 0; i < list.count(); ++i) {
            auto* item = list.item(i);
            const auto& line = openings().at(i).moves;
            const bool match = (!filter.isChecked() || line == prefix || line.startsWith(start))
                && (item->text().contains(query, Qt::CaseInsensitive)
                    || line.contains(query, Qt::CaseInsensitive));
            item->setHidden(!match);
            if (match && ++count == 1)
                first = i;
        }
        list.setCurrentRow(first);
        if (first >= 0)
            list.scrollToItem(list.item(first), QAbstractItemView::PositionAtTop);
        dialog.preview.setVisible(count != 0);
        dialog.status.setText(count > 0
                ? QObject::tr("%1 matching lines").arg(count)
                : QObject::tr("No matches. Clear the search or turn off the move filter."));
    };
    QObject::connect(&search, &QLineEdit::textChanged, &dialog, update);
    QObject::connect(&filter, &QCheckBox::toggled, &dialog, update);
    update();
    search.setFocus();
    if (dialog.exec() != QDialog::Accepted || !result)
        return {};
    result->game.goToPly(dialog.preview.ply());
    return result;
}
} // namespace cines
