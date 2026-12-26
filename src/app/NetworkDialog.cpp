#include "NetworkDialog.hpp"

#include "BoardScene.hpp"
#include "BoardView.hpp"
#include "Client.hpp"
#include "GameController.hpp"
#include "PromotionDialog.hpp"
#include "Server.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkInterface>
#include <QPushButton>
#include <QSaveFile>
#include <QShortcut>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>

namespace cines {
namespace {
using namespace Qt::StringLiterals;

QLabel* paragraph(const QString& text = {})
{
    auto* label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

class NetworkDialog final : public QDialog {
public:
    NetworkDialog(QWidget* parent, const Theme& theme)
        : QDialog(parent)
    {
        setWindowTitle(tr("Private multiplayer"));
        auto* layout = new QVBoxLayout(this);
        layout->addWidget(&pages_);
        pages_.addWidget(setup());
        scene_.setTheme(theme);
        scene_.setAnimationEnabled(false);
        pages_.addWidget(board());
        layout->addWidget(message_);
        auto* leave = new QPushButton(tr("Leave room"));
        layout->addWidget(leave, 0, Qt::AlignRight);
        connect(leave, &QPushButton::clicked, this, &NetworkDialog::reject);
        for (auto* button : findChildren<QPushButton*>())
            button->setAutoDefault(false);
        connect(&client_, &net::Client::changed, this, &NetworkDialog::refresh);
        connect(&client_, &net::Client::clockChanged, this, &NetworkDialog::clocks);
        connect(&client_, &net::Client::notice, message_, &QLabel::setText);
    }

private:
    QWidget* setup()
    {
        auto* form = new QWidget;
        auto* fields = new QFormLayout(form);
        fields->setVerticalSpacing(14);
        auto* mode = new QComboBox;
        mode->addItems(
            {tr("Host a LAN game"), tr("Create on a private server"), tr("Join with an invitation")});
        fields->addRow(tr("&Game"), mode);
        auto* lan = new QComboBox;
        for (const auto& ip : QNetworkInterface::allAddresses()) {
            if (net::privateAddress(ip) && !ip.isLoopback())
                lan->addItem(ip.toString());
        }
        fields->addRow(tr("LAN &address"), lan);
        auto* address = new QLineEdit;
        address->setPlaceholderText(tr("games.example.org or host LAN address"));
        address->setMaxLength(253);
        fields->addRow(tr("&Expected host"), address);
        auto* port = new QSpinBox;
        port->setRange(1, 65535);
        port->setValue(443);
        fields->addRow(tr("&Port"), port);
        auto* card = new QLineEdit;
        card->setMaxLength(8193);
        card->setEchoMode(QLineEdit::Password);
        card->setPlaceholderText(tr("Paste the private invitation"));
        fields->addRow(tr("&Invitation"), card);
        auto* colour = new QComboBox;
        colour->addItems({tr("White"), tr("Black")});
        fields->addRow(tr("Play &as"), colour);
        auto* minutes = new QSpinBox;
        minutes->setRange(0, 1440);
        minutes->setSpecialValueText(tr("Untimed"));
        fields->addRow(tr("&Minutes per player"), minutes);
        auto* extra = new QSpinBox;
        extra->setRange(0, 3600);
        fields->addRow(tr("&Increment in seconds"), extra);
        extra->setEnabled(false);
        connect(minutes, &QSpinBox::valueChanged, extra, [extra](int n) { extra->setEnabled(n > 0); });
        auto* hint = paragraph();
        fields->addRow(hint);
        auto* go = new QPushButton;
        fields->addRow(go);
        const auto updateFields = [=](int index) {
            fields->setRowVisible(lan, index == 0);
            fields->setRowVisible(address, index != 0);
            fields->setRowVisible(port, index != 0);
            fields->setRowVisible(card, index == 2);
            fields->setRowVisible(colour, index != 2);
            fields->setRowVisible(minutes, index != 2);
            fields->setRowVisible(extra, index != 2);
            go->setText(index == 2 ? tr("Join room") : tr("Create room"));
            hint->setText(index == 0 ? tr("Use a private network. Keep this window open while you host.")
                    : index == 1 ? tr("Use a trusted server with a valid certificate. Its operator can see "
                                      "your address and game.")
                                 : tr("Check the host and port with your friend. Use an invitation from a "
                                      "trusted private conversation."));
        };
        connect(mode, &QComboBox::currentIndexChanged, this, updateFields);
        updateFields(0);
        connect(go, &QPushButton::clicked, this, [=, this] {
            const auto index = mode->currentIndex();
            net::Endpoint target;
            target.host = address->text().trimmed().toLower();
            target.port = static_cast<quint16>(port->value());
            if (index == 2) {
                const auto ticket = net::Invitation::parse(card->text().trimmed());
                if (!ticket || ticket->endpoint.host != target.host || ticket->endpoint.port != target.port) {
                    message_->setText(tr("Check the invitation, host and port."));
                    return;
                }
                card->clear();
                enter(ticket->endpoint);
                client_.join(*ticket);
                return;
            }
            if (index == 0) {
                const QHostAddress ip(lan->currentText());
                if (!net::privateAddress(ip) || !storage_.isValid()) {
                    message_->setText(
                        tr("A private IPv4 interface and a writable temporary folder are required."));
                    return;
                }
                auto identity = net::generateIdentity(ip);
                auto server = std::make_unique<net::Server>(storage_.filePath(u"room.sqlite"_s));
                invitation_ = net::randomHex(32);
                if (!identity || !server->start(ip, 0, *identity, invitation_)) {
                    message_->setText(tr("Could not start the encrypted LAN room."));
                    return;
                }
                target = {ip.toString(), server->serverPort(), identity->anchor, identity->pin};
                server_ = std::move(server);
            } else {
                if (!target.valid()) {
                    message_->setText(tr("Enter the server DNS name without a URL or path."));
                    return;
                }
                invitation_ = net::randomHex(32);
            }
            enter(target);
            client_.create(target, invitation_, colour->currentIndex() == 0, minutes->value() * 60,
                minutes->value() ? extra->value() : 0);
        });
        return form;
    }

    void enter(const net::Endpoint& target)
    {
        endpoint_ = target;
        destination_->setText(tr("%1 on port %2").arg(target.host).arg(target.port));
        pages_.setCurrentIndex(1);
        resize(920, 640);
        refresh();
    }

    QWidget* board()
    {
        auto* page = new QWidget;
        auto* layout = new QHBoxLayout(page);
        view_ = new BoardView(controller_, scene_, page);
        new QShortcut(QKeySequence(Qt::Key_F6), page, view_, &BoardView::focusBoard);
        layout->addWidget(view_, 1);
        auto* side = new QWidget;
        side->setFixedWidth(255);
        auto* actions = new QVBoxLayout(side);
        layout->addWidget(side);
        auto font = status_->font();
        font.setBold(true);
        status_->setFont(font);
        clock_->setFont(font);
        actions->addWidget(destination_);
        actions->addWidget(details_);
        actions->addWidget(clock_);
        actions->addWidget(status_);
        actions->addWidget(pairing_);
        actions->addWidget(copy_);
        actions->addWidget(ready_);
        actions->addWidget(cancel_);
        actions->addWidget(offer_);
        actions->addWidget(accept_);
        actions->addWidget(resign_);
        actions->addWidget(save_);
        actions->addWidget(rematch_);
        actions->addStretch();
        actions->addWidget(
            paragraph(tr("F6 focuses the board. Use arrows and Space to play. Press T for the clock.")));
        connect(&controller_, &GameController::positionChanged, &scene_, &BoardScene::rebuildPieces);
        connect(&controller_, &GameController::selectionChanged, &scene_, &BoardScene::updateSelection);
        connect(&controller_, &GameController::promotionRequested, this,
            [this](chess::Square, chess::Square, chess::Color sideToMove) {
                PromotionDialog pick(sideToMove, scene_.renderer(), this);
                connect(&client_, &net::Client::changed, &pick, &QDialog::reject);
                pick.exec();
                controller_.finishPromotion(pick.chosenPiece());
            });
        connect(&controller_, &GameController::moveRequested, this, [this](const QString& uci) {
            const bool draw = offer_->isChecked();
            offer_->setChecked(false);
            if (!client_.submit(u"move"_s, uci, draw))
                refresh();
        });
        connect(copy_, &QPushButton::clicked, this, [this] {
            if (invitation_.isEmpty() || !client_.connected())
                return;
            const net::Invitation token{endpoint_, client_.state().value(u"room").toString(), invitation_};
            QApplication::clipboard()->setText(token.card());
            message_->setText(tr("Copied. Share privately. Clipboard history may keep a copy."));
        });
        connect(ready_, &QPushButton::clicked, this, [this] { client_.submit(u"ready"_s); });
        connect(cancel_, &QPushButton::clicked, this, [this] { client_.submit(u"cancel"_s); });
        connect(rematch_, &QPushButton::clicked, this, [this] { client_.submit(u"rematch"_s); });
        connect(
            accept_, &QPushButton::clicked, this, [this] { confirm(tr("Accept this draw?"), u"accept"_s); });
        connect(
            resign_, &QPushButton::clicked, this, [this] { confirm(tr("Resign this game?"), u"resign"_s); });
        connect(save_, &QPushButton::clicked, this, [this] {
            const auto pgn = client_.finalPgn();
            if (pgn.isEmpty())
                return;
            const auto path = QFileDialog::getSaveFileName(
                this, tr("Save game"), u"game.pgn"_s, tr("Chess games (*.pgn)"));
            if (path.isEmpty())
                return;
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly) || file.write(pgn) != pgn.size() || !file.commit())
                message_->setText(tr("Could not save the game."));
        });
        return page;
    }

    void confirm(const QString& prompt, const QString& action)
    {
        QMessageBox box(
            QMessageBox::Question, windowTitle(), prompt, QMessageBox::Yes | QMessageBox::No, this);
        box.setDefaultButton(QMessageBox::No);
        connect(&client_, &net::Client::changed, &box, &QDialog::reject);
        if (box.exec() == QMessageBox::Yes)
            client_.submit(action);
    }

    void clocks()
    {
        const bool timed = client_.state().value(u"initialMs").toInt() > 0;
        controller_.showRoomClock(
            timed, client_.time(chess::Color::White), client_.time(chess::Color::Black));
        clock_->setText(timed ? tr("White %1   Black %2")
                                    .arg(controller_.timeLeft(chess::Color::White),
                                        controller_.timeLeft(chess::Color::Black))
                              : tr("Untimed"));
    }

    void refresh()
    {
        const auto& state = client_.state();
        const auto phase = state.value(u"phase").toString();
        const auto assignment = state.value(u"assignment").toString();
        const auto reason = state.value(u"reason").toString();
        const bool waiting = phase == u"waiting";
        const bool live = phase == u"live";
        const bool final = phase == u"final";
        const bool white = state.value(u"white") == client_.seat();
        const bool active = client_.connected() && !client_.pending();
        const bool turn = live && active && net::mover(state) == client_.seat();
        const bool approved = state.value(u"ready").toArray().contains(client_.seat());
        const auto offers = state.value(u"offers").toArray();
        const bool offered = !offers.isEmpty() && offers.last() == state.value(u"rev");
        message_->clear();
        if (!assignment.isEmpty() || phase == u"closed")
            invitation_.clear();
        details_->setText(state.isEmpty() ? QString()
                                          : tr("You play %1 · %2")
                                                .arg(white ? tr("White") : tr("Black"),
                                                    state.value(u"initialMs").toInt()
                                                        ? tr("%1 s + %2 s")
                                                              .arg(state.value(u"initialMs").toInt() / 1000)
                                                              .arg(state.value(u"incrementMs").toInt() / 1000)
                                                        : tr("Untimed")));
        QString status;
        if (final)
            status = reason == u"aborted"
                ? tr("Game interrupted. No result.")
                : tr("Result %1 · %2").arg(state.value(u"result").toString(), reason);
        else if (phase == u"closed")
            status = tr("Room closed");
        else if (!client_.connected())
            status = client_.canResume() ? tr("Reconnecting…")
                : state.isEmpty()        ? tr("Waiting for a connection")
                                         : tr("Disconnected");
        else if (client_.pending())
            status = tr("Waiting for confirmation…");
        else if (waiting)
            status = assignment.isEmpty() ? tr("Waiting for a friend")
                : approved                ? tr("Waiting for your friend to confirm")
                                          : tr("Confirm your opponent");
        else
            status = turn ? tr("Your move") : tr("Opponent’s move");
        status_->setText(status);
        pairing_->setVisible(waiting);
        pairing_->setText(assignment.isEmpty()
                ? tr("The invitation works once and expires after 10 minutes. Share only with your friend.")
                : tr("Compare this code with your friend before you confirm.\n%1").arg(assignment));
        copy_->setVisible(waiting && !invitation_.isEmpty());
        copy_->setEnabled(active);
        ready_->setVisible(waiting && !assignment.isEmpty() && !approved);
        ready_->setEnabled(active);
        cancel_->setVisible(waiting);
        cancel_->setEnabled(active);
        if (!turn)
            offer_->setChecked(false);
        offer_->setVisible(live);
        offer_->setEnabled(turn);
        accept_->setVisible(turn && offered);
        resign_->setVisible(live);
        resign_->setEnabled(turn);
        save_->setVisible(final);
        rematch_->setVisible(final && reason != u"aborted");
        rematch_->setEnabled(active && !state.value(u"votes").toArray().contains(client_.seat()));
        scene_.setFlipped(!white && !state.isEmpty());
        controller_.showRoom(client_.game(), turn, status);
        clocks();
    }

    void reject() override
    {
        if (client_.state().value(u"phase") == u"live"_s) {
            const auto text = server_ ? tr("Stop hosting? The game will end without a winner.")
                                      : tr("Leave this game? You will lose your seat. The opponent’s clock "
                                           "or yours may still run.");
            if (QMessageBox::question(
                    this, windowTitle(), text, QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                != QMessageBox::Yes)
                return;
        }
        client_.leave();
        if (server_) {
            if (!isEnabled())
                return;
            setEnabled(false);
            server_->finishHosting();
            // Give the closing handshake a turn on the shared event loop.
            QTimer::singleShot(250, this, [this] { QDialog::reject(); });
        } else {
            QDialog::reject();
        }
    }

    QTemporaryDir storage_;
    std::unique_ptr<net::Server> server_;
    net::Client client_;
    GameController controller_;
    BoardScene scene_{controller_};
    QStackedWidget pages_;
    BoardView* view_ = nullptr;
    QLabel* destination_ = paragraph();
    QLabel* details_ = paragraph();
    QLabel* clock_ = paragraph();
    QLabel* status_ = paragraph();
    QLabel* pairing_ = paragraph();
    QLabel* message_ = paragraph();
    QPushButton* copy_ = new QPushButton(tr("Copy private invitation"));
    QPushButton* ready_ = new QPushButton(tr("Confirm and play"));
    QPushButton* cancel_ = new QPushButton(tr("Cancel game"));
    QCheckBox* offer_ = new QCheckBox(tr("Offer draw with my move"));
    QPushButton* accept_ = new QPushButton(tr("Accept draw…"));
    QPushButton* resign_ = new QPushButton(tr("Resign…"));
    QPushButton* rematch_ = new QPushButton(tr("Request rematch"));
    QPushButton* save_ = new QPushButton(tr("Save PGN…"));
    net::Endpoint endpoint_;
    QString invitation_;
};
} // namespace

void openNetworkGame(QWidget* parent, const Theme& theme)
{
    NetworkDialog dialog(parent, theme);
    dialog.exec();
}
} // namespace cines
