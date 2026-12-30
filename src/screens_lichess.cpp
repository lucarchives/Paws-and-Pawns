// Jeu en ligne par la Board API officielle de Lichess.
#include "board_view.hpp"
#include "screens.hpp"
#include "widgets.hpp"

namespace {

using chess::Color;

class LichessScreen : public Screen {
public:
    bool acceptsOnlineGame() const override { return true; }

    void update(App& app, const Input& input) override {
        lichess::LichessClient& client = *app.lichess;
        if (input.action == Action::Back) {
            if (client.searching()) client.cancelQuickMatch();
            app.online.expecting = false;
            return app.pop();
        }
        if (tall()) sheet_.update(input);
        const int chosen = focus_.update(app, input);
        if (!client.authenticated()) {
            if (chosen == 0 && !client.tokenValidationPending()) askToken(app);
            return;
        }
        if (input.action == Action::X && client.searching()) {
            app.online.expecting = false;
            return client.cancelQuickMatch();
        }
        if (chosen < 0) return;
        if (chosen < 3) {
            if (client.searching()) return app.toast("Une recherche est déjà en cours");
            app.online.expecting = true;
            client.startQuickMatch(static_cast<lichess::TimeControl>(chosen));
        } else if (chosen == 3) {
            app.askText("Défier un joueur", "Pseudo Lichess, partie amicale 10+0.", "", 30, false,
                        [&app](const std::string& name) {
                            app.online.expecting = true;
                            app.lichess->createChallenge(name, lichess::TimeControl::Rapid);
                            app.toast(say("Défi envoyé à {0}", {name}));
                        });
        } else if (chosen == 4) {
            app.ask("Se déconnecter de Lichess ?", "Le jeton sera révoqué et effacé de la console.",
                    {"Rester connecté", "Se déconnecter"},
                    [&app](int choice) { if (choice == 1) { app.lichess->logout(); app.online.games.clear(); } }, true);
        } else if (chosen >= 100 && chosen < 100 + static_cast<int>(app.online.games.size())) {
            app.online.open(app, app.online.games[chosen - 100].id);
        } else if (chosen >= 200 && chosen < 200 + static_cast<int>(client.incomingChallenges().size())) {
            const lichess::Challenge challenge = client.incomingChallenges()[chosen - 200];
            app.ask(say("Défi de {0}", {challenge.username}), say("Cadence : {0}", {challenge.timeControl}),
                    {"Refuser", "Accepter"}, [&app, id = challenge.id](int choice) {
                        if (choice == 0) return app.lichess->declineChallenge(id);
                        app.online.expecting = true;
                        app.lichess->acceptChallenge(id);
                    });
        }
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        lichess::LichessClient& client = *app.lichess;
        if (tall()) title(app, "Jouer en ligne"), backButton(app), band.wanted = client.authenticated() ? 0 : 3 * 132 + 60 + 74;
        column(app, "chat/cote", {upper(tr("En ligne"))}, client.authenticated() ? client.username() : "Lichess",
               client.authenticated() ? "L'ordinateur n'intervient jamais dans vos parties en ligne." : "Avec un compte Lichess gratuit");
        if (!client.authenticated()) return drawLogin(app);
        if (!tall()) title(app, "Jouer en ligne", Content.x);
        const int from = tall() ? sheet_.begin(app) : 100, height = tall() ? 86 : 105;
        static const struct { const char* name; const char* detail; const char* pace; } modes[5] = {
            {"Rapide", "10 minutes chacun", "10+0"}, {"Classique", "30 minutes chacun", "30+0"}, {"Correspondance", "Un jour par coup", ""},
            {"Défier un joueur", "Partie amicale par pseudo", "10+0"}, {"Se déconnecter", "Révoque le jeton enregistré", ""}};
        for (int i = 0; i < 5; ++i) {
            const SDL_Rect rect{tall() ? 16 : 424, from + i * (height + 8), tall() ? 528 : 460, height};
            const bool leaving = i == 4;
            const SDL_Color ink = focus_.id == i || !leaving ? choice(app, rect, focus_.id == i) : tile(app, rect, mix(t.back, {0, 0, 0, 255}, 0.12F));
            const int width = modes[i].pace[0] == 0 ? 0 : app.gfx.middle(modes[i].pace, rect.x + rect.w - 24, rect.y + height / 2, tall() ? 36 : 44, focus_.id == i && !tall() ? ink : t.action, Align::Right) + 16;
            app.gfx.middle(modes[i].name, rect.x + 24, rect.y + height * 41 / 105, tall() ? 36 : 44, ink, Align::Left, Title, rect.w - 48 - width);
            app.gfx.middle(modes[i].detail, rect.x + 24, rect.y + height * 78 / 105, 18, ink, Align::Left, Plain, rect.w - 48 - width);
            app.zone(rect, i);
        }
        int y = tall() ? from + 5 * (height + 8) + 6 : 100;
        const int Side = side(), SideWidth = sideWidth();
        if (client.searching()) {
            const SDL_Rect rect{Side, y, SideWidth, 162};
            const SDL_Color ink = tile(app, rect, t.deep);
            plainCat(app, "blanc/suit", {rect.x + rect.w - 128, rect.y + 74, 114, 88}, t.deep);
            app.gfx.paragraph(tr("Recherche d'un adversaire") + std::string(app.now() / 400 % 4, '.'), rect.x + 22, rect.y + 18, rect.w - 44, 34, ink, 72, Align::Left, Title);
            app.gfx.middle("X pour annuler", rect.x + 22, rect.y + 134, 18, t.soft, Align::Left, Plain, 200);
            app.actionZone(rect, Action::X);
            y += 174;
        }
        y = list(app, y, "Parties en cours", app.online.games.size(), 100, [&](std::size_t i) {
            const Online::Listed& game = app.online.games[i];
            return Row{game.opponent, game.myTurn ? "À vous de jouer" : "Reprendre", game.myTurn ? 1 : 0};
        });
        y = list(app, y, "Défis reçus", client.incomingChallenges().size(), 200, [&](std::size_t i) {
            const lichess::Challenge& challenge = client.incomingChallenges()[i];
            return Row{challenge.username, challenge.timeControl, -1};
        });
        if (tall()) {
            y += app.gfx.paragraph(app.online.notice, Side, y, SideWidth, 17, t.onBack, 80);
            return sheet_.end(app, y);
        }
        if (y < 600) app.gfx.paragraph(app.online.notice, Side, y, SideWidth, 17, t.onBack, 652 - y);
        std::vector<Hint> commands{{Action::Confirm, "Choisir"}, {Action::Back, "Retour"}};
        if (client.searching()) commands.insert(commands.begin() + 1, {Action::X, "Annuler la recherche"});
        footer(app, commands, Content.x);
    }

private:
    static int side() { return tall() ? 16 : 896; }
    static int sideWidth() { return tall() ? 528 : 358; }
    Sheet sheet_;
    struct Row {
        std::string name, detail;
        int turn;  // 1 : à vous, 0 : à l'autre, -1 : sans objet
    };

    template <class Describe>
    int list(App& app, int y, const std::string& heading, std::size_t count, int base, Describe describe) {
        const Theme& t = app.theme();
        const int Side = side(), SideWidth = sideWidth();
        app.gfx.middle(heading, Side, y + 10, 18, t.onBack, Align::Left, Bold, SideWidth);
        y += 28;
        if (count == 0) {
            app.gfx.middle("Rien pour l'instant", Side, y + 12, 17, t.onBack, Align::Left, Plain, SideWidth);
            return y + 42;
        }
        for (std::size_t i = 0; i < count && (tall() || (i < 4 && y < 590)); ++i) {
            const Row row = describe(i);
            const int id = base + static_cast<int>(i);
            const SDL_Rect rect{Side, y, SideWidth, 66};
            const bool focused = focus_.id == id && !tall();
            const SDL_Color ink = choice(app, rect, focused, base == 200);
            int right = rect.x + rect.w - 18;
            if (row.turn >= 0) {
                eye(app, {right - 42, rect.y + 20, 42, 26}, row.turn == 1, ink, focused ? t.accent : t.card);
                right -= 52;
            }
            const int width = app.gfx.middle(row.detail, right, rect.y + 33, 16, ink, Align::Right, Plain, 130);
            app.gfx.middle(row.name, rect.x + 18, rect.y + 33, 19, ink, Align::Left, Bold, right - width - rect.x - 30);
            app.zone(rect, id);
            y += 74;
        }
        return y + 10;
    }

    void drawLogin(App& app) {
        const Theme& t = app.theme();
        const bool pending = app.lichess->tokenValidationPending();
        if (!tall()) title(app, "Connecter votre compte", Content.x);
        static const std::pair<const char*, const char*> steps[3] = {
            {"Sur un téléphone ou un ordinateur, ouvrez", "lichess.org/account/oauth/token/create"},
            {"Créez un jeton avec la seule permission", "Jouer des parties avec l'API board (board:play)"},
            {"Saisissez ce jeton ici", "Il est enregistré en clair sur la carte SD : ne la prêtez pas sans vous déconnecter"}};
        for (int i = 0; i < 3; ++i) {
            const SDL_Rect rect{Content.x, (tall() ? Content.y : 104) + i * 132, Content.w, 124};
            const int number = tall() ? 42 : 56, left = tall() ? 80 : 112;
            const SDL_Color ink = tile(app, rect, i == 1 ? t.other : t.card);
            app.gfx.middle(std::to_string(i + 1), rect.x + number, rect.y + 62, tall() ? 70 : 90, i == 1 ? ink : t.action, Align::Center);
            if (tall()) {
                const int first = app.gfx.textWidth(tr(steps[i].first), 28, Title) > rect.w - left - 16 ? 64 : 30, second = app.gfx.paragraphHeight(steps[i].second, rect.w - left - 16, 18);
                const int at = rect.y + std::max(6, (rect.h - first - second - 6) / 2);
                const int used = app.gfx.paragraph(steps[i].first, rect.x + left, at, rect.w - left - 16, 28, ink, 56, Align::Left, Title);
                app.gfx.paragraph(steps[i].second, rect.x + left, at + 6 + used, rect.w - left - 16, 18, ink, 98 - used);
                continue;
            }
            app.gfx.middle(steps[i].first, rect.x + 112, rect.y + 42, 34, ink, Align::Left, Title, rect.w - 140);
            app.gfx.paragraph(steps[i].second, rect.x + 112, rect.y + 66, rect.w - 140, 19, ink, 48);
        }
        if (tall()) {
            app.gfx.paragraph(app.online.notice, Content.x, Content.y + 404, Content.w, 18, t.onBack, 60);
            return bottomButton(app, pending ? "Vérification..." : "Saisir le jeton", 0);
        }
        if (!app.online.notice.empty()) app.gfx.paragraph(app.online.notice, Content.x, 502, Content.w, 18, t.onBack, 44);
        const SDL_Rect go{Content.x, 552, Content.w, 104};
        const SDL_Color ink = tile(app, go, t.accent);
        app.gfx.middle(pending ? "Vérification..." : "Saisir le jeton", go.x + 32, go.y + 52, 60, ink, Align::Left, Title, 660);
        key(app, "A", go.x + go.w - 58, go.y + 52, 26, t.deep, t.onDeep);
        app.zone(go, 0);
        footer(app, {{Action::Confirm, "Saisir"}, {Action::Back, "Retour"}}, Content.x);
    }

    void askToken(App& app) {
        app.askText("Jeton Lichess", "Jeton personnel avec la permission board:play.", "", 512, true,
                    [&app](const std::string& value) {
                        std::string token = value, error;
                        while (!token.empty() && token.back() == ' ') token.pop_back();
                        if (!app.lichess->connectWithPersonalToken(token, error)) app.toast(error);
                        std::fill(token.begin(), token.end(), '\0');
                    });
    }

    Focus focus_;
};

class OnlineGameScreen : public Screen {
public:
    bool acceptsOnlineGame() const override { return true; }

    void update(App& app, const Input& input) override {
        OnlineGame& game = app.online.game;
        if (!oriented_ && game.synced) {
            oriented_ = true;
            board_.flipped = game.side == Color::Black;
            board_.cursor = board_.flipped ? 52 : 12;
            app.audio.play("debut");
        }
        lastSeconds(app, game.synced && !game.finished && game.record.last().sideToMove == game.side ? game.remaining(game.side, app.now()) : 0, second_);
        if (input.action == Action::Back || (game.finished && input.action == Action::Confirm)) {
            if (input.direct || !board_.cancel()) leave(app);
            return;
        }
        if (game.finished && input.action == Action::X && game.record.size() > 0) {
            ReviewSetup::Player mine{game.player, game.playerInfo, ""}, other{game.opponent, game.opponentInfo, ""};
            const bool white = game.side == Color::White;
            ReviewSetup review{game.record, white ? mine : other, white ? other : mine, game.endMessage(), board_.flipped};
            for (const FinishedGame& kept : app.history.games()) if (!game.id.empty() && kept.reference == game.id) review.game = kept.id;
            review.mine = game.side;
            review.opponent = game.opponent;
            review.date = todayText();
            return app.push(makeReviewScreen(std::move(review)));
        }
        if (browse(game.record, input.action)) return board_.show(app, game.record);
        if (const auto ply = moves_.update(app, input, game.record)) game.record.goTo(*ply);
        const bool live = game.synced && !game.finished;
        if (live && input.action == Action::X) return draws(app);
        if (live && input.action == Action::Minus) {
            return app.ask("Abandonner ?", "La partie sera perdue.", {"Continuer à jouer", "Abandonner"},
                           [&app](int choice) { if (choice == 1) app.lichess->resign(app.online.game.id); }, true);
        }
        if (input.action == Action::Y) board_.flipped = !board_.flipped;
        const bool myTurn = live && !game.pending && game.record.atEnd() && game.record.last().sideToMove == game.side;
        if (const auto move = board_.update(app, input, myTurn)) {
            // Affiché tout de suite, annulé si Lichess refuse le coup.
            game.record.play(*move);
            game.pending = true;
            app.lichess->sendMove(game.id, chess::toUci(*move), game.offerDraw);
            game.offerDraw = false;
        }
        board_.show(app, game.record);
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const OnlineGame& game = app.online.game;
        share(262);
        board_.draw(app);
        const Color high = board_.flipped ? Color::White : Color::Black, low = board_.flipped ? Color::Black : Color::White;
        for (const Color color : {high, low}) {
            const PlayerInfo player = info(app, color);
            const bool top = color == high;
            if (!top) below(app, 412);
            playerStage(app, top ? sceneOf(220) : SDL_Rect{SidePanel.x, 412, SidePanel.w, tall() ? 116 : KeysTop - 412}, player, top ? app.theme().foe : t.accent, player.clock);
        }
        if (!tall()) app.gfx.round({SidePanel.x, 220, SidePanel.w, 192}, 0, t.deep);
        else panel(app, 528);
        std::string line = "Connexion à la partie...";
        if (game.finished) line = game.endMessage();
        else if (game.synced) line = game.pending ? "Envoi du coup..." : game.record.last().sideToMove == game.side ? "À vous de jouer" : "Au tour de l'adversaire";
        std::string detail = openingLabel(app, game.record);
        if (game.finished) detail = "X pour le bilan complet, A pour revenir au menu";
        else if (game.opponentOffersDraw) detail = "Nulle proposée par l'adversaire, X pour répondre";
        else if (game.offerDraw) detail = "Nulle proposée avec votre prochain coup";
        else if (game.opponentGone) detail = "Adversaire déconnecté";
        std::vector<Hint> commands{{Action::L, "Reculer"}, {Action::R, "Avancer"}, {Action::Y, "Retourner"}, {Action::Back, "Quitter"}};
        if (game.finished) commands.insert(commands.begin(), {{Action::Confirm, "Terminer"}, {Action::X, "Bilan"}});
        else commands.insert(commands.begin(), {{Action::X, "Nulle"}, {Action::Minus, "Abandonner"}});
        if (tall()) {
            app.gfx.middle(line, PanelLeft, 552, 34, t.accent, Align::Left, Title, PanelWidth);
            if (KeysTop > 600) app.gfx.middle(detail, PanelLeft, 582, 17, t.soft, Align::Left, Plain, PanelWidth);
            moves_.view = {0, 598, ScreenWidth, std::min(52, KeysTop - 6 - 598)};
            moves_.draw(app, game.record);
            return keys(app, commands, game.finished);
        }
        const int used = app.gfx.paragraph(line, PanelLeft, 232, 240, 42, t.accent, 84, Align::Left, Title);
        app.gfx.paragraph(detail, PanelLeft, 240 + used, 240, 17, t.soft, 60);
        captures(app, PanelLeft, 386, 236, low, game.record.shown());
        captures(app, 1006, 386, PanelRight - 1006, high, game.record.shown());
        moves_.view = {982, 224, PanelRight - 982 + 12, 142};
        moves_.draw(app, game.record);
        keys(app, commands, game.finished);
    }

private:
    static PlayerInfo info(const App& app, Color color) {
        const OnlineGame& game = app.online.game;
        const bool mine = color == game.side;
        PlayerInfo player;
        player.color = color;
        player.name = mine ? game.player : game.opponent;
        player.detail = mine ? game.playerInfo : game.opponentInfo;
        player.clock = clockText(game.remaining(color, app.now()));
        player.active = game.synced && !game.finished && game.record.last().sideToMove == color;
        return player;
    }

    static void draws(App& app) {
        OnlineGame& game = app.online.game;
        if (game.opponentOffersDraw) {
            app.ask("Accepter la nulle ?", "Votre adversaire propose de partager le point.", {"Refuser", "Accepter"},
                    [&app](int choice) { app.lichess->acceptDraw(app.online.game.id, choice == 1); });
            return;
        }
        game.offerDraw = !game.offerDraw;
        app.toast(game.offerDraw ? "La nulle sera proposée avec votre prochain coup" : "Proposition de nulle retirée");
    }

    static void leave(App& app) {
        const auto exit = [&app] {
            app.online.leave(app);
            app.pop();
        };
        if (app.online.game.finished || !app.online.game.synced) return exit();
        app.ask("Quitter la partie ?", "Elle continue sur Lichess et votre pendule tourne. Vous pourrez la reprendre.",
                {"Rester", "Quitter"}, [exit](int choice) { if (choice == 1) exit(); }, true);
    }

    BoardView board_;
    MoveList moves_;
    bool oriented_ = false;
    int second_ = -1;
};

}  // namespace

std::unique_ptr<Screen> makeLichessScreen() { return std::make_unique<LichessScreen>(); }
std::unique_ptr<Screen> makeOnlineGameScreen() { return std::make_unique<OnlineGameScreen>(); }
