// Profil, classements et parties chess.com (lecture seule).
#include "board_view.hpp"
#include "screens.hpp"
#include "widgets.hpp"

namespace {

using chess::Color;

class ReplayScreen : public Screen {
public:
    ReplayScreen(const chesscom::Game& game, const std::string& username) : game_(game) {
        const chess::PgnGame pgn = chess::parsePgn(game.pgn);
        record_ = GameRecord(pgn.start);
        for (const chess::Move& move : pgn.moves) record_.play(move);
        complete_ = pgn.valid;
        board_.flipped = !game.playedWhite(username);
        if (!game.ongoing) record_.goTo(0);
    }

    void update(App& app, const Input& input) override {
        if (!complete_ && !warned_) {
            warned_ = true;
            app.toast("Partie lue partiellement");
        }
        if (input.action == Action::Back) return app.pop();
        if (input.action == Action::Y) board_.flipped = !board_.flipped;
        if (input.action == Action::X && !game_.ongoing) {
            GameSetup setup;
            setup.start = record_.shown();
            setup.human = setup.start.sideToMove;
            setup.opponent = app.settings.bot;
            return resumeOr(app, setup, [&app, setup] { app.push(makeGameScreen(setup)); });
        }
        if (!game_.ongoing && record_.size() > 0 && (input.action == Action::Plus || (input.tapped && app.hit(input.x, input.y) == ReviewZone))) {
            return app.push(makeReviewScreen({record_, reviewer(true), reviewer(false), outcome(), board_.flipped}));
        }
        Action action = input.action;
        if (action == Action::Left) action = Action::L;
        if (action == Action::Right || action == Action::Confirm) action = Action::R;
        if (action == Action::Up) action = Action::ZL;
        if (action == Action::Down) action = Action::ZR;
        browse(record_, action);
        if (const auto ply = moves_.update(app, input, record_)) record_.goTo(*ply);
        // Toucher la moitié droite du plateau avance, la gauche recule.
        const SDL_Point point{input.x, input.y};
        if (input.tapped && SDL_PointInRect(&point, &board_.rect)) {
            browse(record_, input.x > board_.rect.x + board_.rect.w / 2 ? Action::R : Action::L);
        }
        board_.show(app, record_);
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        share(300);
        board_.draw(app, false);
        const Color high = board_.flipped ? Color::White : Color::Black, low = board_.flipped ? Color::Black : Color::White;
        const bool ended = !game_.ongoing;
        for (const Color color : {high, low}) {
            const bool top = color == high;
            const PlayerInfo player = info(color);
            // Celui qui vient de jouer dit son coup.
            const std::size_t ply = record_.view();
            const bool moved = ply > 0 && !player.active;
            if (!top) below(app, 432);
            playerStage(app, top ? sceneOf(210) : SDL_Rect{SidePanel.x, 432, SidePanel.w, tall() ? 116 : KeysTop - 432}, player, top ? app.theme().foe : t.accent,
                        moved ? app.san(record_.sans()[ply - 1]) : upper(tr(color == Color::White ? "Blancs" : "Noirs")));
        }
        std::vector<Hint> commands{{Action::L, "Reculer"}, {Action::R, "Avancer"}, {Action::Y, "Retourner"}, {Action::Back, "Retour"}};
        if (ended) commands.insert(commands.begin() + 2, {{Action::X, "Jouer d'ici"}, {Action::Plus, "Bilan"}});
        if (tall()) {
            panel(app, 548);
            const std::string opening = openingLabel(app, record_);
            app.gfx.middle(outcome(), PanelLeft, 572, 32, t.onDeep, Align::Left, Title, PanelWidth);
            if (KeysTop > 620) app.gfx.middle(opening.empty() ? chesscom::timeText(game_) + ", " + chesscom::dateText(game_.endTime) : opening, PanelLeft, 602, 17, t.soft, Align::Left, Plain, PanelWidth);
            moves_.view = {0, 618, ScreenWidth, std::min(52, KeysTop - 6 - 618)};
            moves_.draw(app, record_);
            return keys(app, commands);
        }
        app.gfx.round({SidePanel.x, 210, SidePanel.w, 222}, 0, t.deep);
        const int used = app.gfx.paragraph(outcome(), PanelLeft, 222, 240, 32, t.onDeep, 70, Align::Left, Title);
        const std::string opening = openingLabel(app, record_);
        app.gfx.paragraph(opening.empty() ? chesscom::timeText(game_) + ", " + chesscom::dateText(game_.endTime) : opening, PanelLeft, 228 + used, 240, 17, t.soft, 48);
        if (ended && record_.size() > 0) {
            const SDL_Rect go{PanelLeft, 368, 240, 52};
            const SDL_Color word = tile(app, go, t.accent);
            app.gfx.middle("Bilan complet", go.x + 16, go.y + 26, 30, word, Align::Left, Title, 172);
            key(app, "+", go.x + go.w - 28, go.y + 26, 15, t.deep, t.onDeep);
            app.zone(go, ReviewZone);
        }
        moves_.view = {982, 214, PanelRight - 982 + 12, 212};
        moves_.draw(app, record_);
        keys(app, commands);
    }

private:
    static constexpr int ReviewZone = 700;

    ReviewSetup::Player reviewer(bool white) const {
        const int rating = white ? game_.whiteRating : game_.blackRating;
        return {white ? game_.white : game_.black, rating > 0 ? std::to_string(rating) : "", ""};
    }

    PlayerInfo info(Color color) const {
        PlayerInfo player;
        const bool white = color == Color::White;
        player.color = color;
        player.name = white ? game_.white : game_.black;
        const int rating = white ? game_.whiteRating : game_.blackRating;
        if (rating > 0) player.detail = std::to_string(rating);
        player.active = record_.shown().sideToMove == color;
        return player;
    }

    std::string outcome() const {
        if (game_.ongoing) return "Partie en cours, consultation seule";
        const bool whiteWon = game_.whiteResult == "win", blackWon = game_.blackResult == "win";
        if (!whiteWon && !blackWon) return say("Partie nulle ({0})", {chesscom::resultText(game_.whiteResult)});
        const std::string reason = chesscom::resultText(whiteWon ? game_.blackResult : game_.whiteResult);
        return say(whiteWon ? "Victoire des Blancs ({0})" : "Victoire des Noirs ({0})", {reason});
    }

    chesscom::Game game_;
    GameRecord record_;
    BoardView board_;
    MoveList moves_;
    bool complete_ = true, warned_ = false;
};

class ChessComScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        chesscom::Client& client = app.chesscom;
        if (!opened_) {
            opened_ = true;
            if (!app.settings.chesscomUser.empty()) client.open(app.settings.chesscomUser);
            else client.close();
        }
        if (input.action == Action::Back) {
            app.http.cancelAll();
            client.close();
            return app.pop();
        }
        if (input.action == Action::Y) return askUser(app);
        if (app.settings.chesscomUser.empty() || !client.profile()) {
            if (input.action != Action::Confirm && !(input.tapped && app.hit(input.x, input.y) == 1)) return;
            if (app.settings.chesscomUser.empty()) askUser(app);
            else if (!client.loading()) client.open(app.settings.chesscomUser);
            return;
        }
        const int last = static_cast<int>(client.months().size()) - 1;
        if (input.action == Action::X) {
            list_.reset();
            if (client.month() < 0) client.loadMonth(last);
            else client.loadOngoing();
            return;
        }
        if ((input.action == Action::L || input.action == Action::Left) && client.month() > 0) {
            list_.reset();
            return client.loadMonth(client.month() - 1);
        }
        if ((input.action == Action::R || input.action == Action::Right) && client.month() >= 0 && client.month() < last) {
            list_.reset();
            return client.loadMonth(client.month() + 1);
        }
        const int chosen = list_.update(app, input, static_cast<int>(client.games().size()));
        if (chosen >= 0) {
            app.push(std::make_unique<ReplayScreen>(client.games()[chosen], client.profile()->username));
        }
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const chesscom::Client& client = app.chesscom;
        if (app.settings.chesscomUser.empty() || !client.profile()) return drawWelcome(app);

        const chesscom::Profile& profile = *client.profile();
        if (tall()) return drawTall(app, profile);
        // Le chat remonte un peu : ses classements tiennent dessous.
        constexpr float Scale = 400 / 212.0F;
        app.gfx.fill({static_cast<int>(14 * Scale), 340, static_cast<int>(184 * Scale), 380}, t.cat);
        talkingCat(app, "chat/vus", 6 * Scale, -22, Scale, t.back, {upper(profile.username), Jaw::Grin, 198, 60});
        const SDL_Color ink = inkOn(app, t.cat);
        int y = 482;
        std::string about = profile.title + (profile.title.empty() || profile.name.empty() ? "" : " ") + profile.name;
        if (profile.country.size() == 2 && profile.country != "XX") about += (about.empty() ? "" : ", ") + profile.country;
        const int step = profile.ratings.size() > 4 ? 41 : 48;
        for (const chesscom::Rating& rating : profile.ratings) {
            if (y + step > 690) break;
            app.gfx.fill({44, y, 312, 3}, mix(t.cat, ink, 0.18F));
            app.gfx.middle(rating.name, 44, y + step / 2 + 2, 17, ink, Align::Left, Plain, 112);
            app.gfx.middle(std::to_string(rating.last), 162, y + step / 2 + 2, 38, t.eye);
            app.gfx.middle(say("max {0}", {std::to_string(rating.best)}), 356, y + step / 2 + 2, 17, ink, Align::Right, Plain, 100);
            y += step;
        }
        app.gfx.middle(about, 200, 702, 15, ink, Align::Center, Plain, 312);

        const int last = static_cast<int>(client.months().size()) - 1;
        title(app, "Chess.com", Content.x, 300);
        const std::string month = client.month() < 0 ? tr("Parties en cours") : say("Parties de {0}", {chesscom::monthText(client.months()[client.month()])});
        std::string count = plural(client.games().size(), "partie", "parties");
        if (client.skipped() > 0) count = say("{0}, {1}", {count, plural(client.skipped(), "variante masquée", "variantes masquées")});
        app.gfx.middle(month, Content.x + Content.w, 44, 20, t.onBack, Align::Right, Bold, 500);
        app.gfx.middle(!client.loading() && client.error().empty() ? count : std::string(), Content.x + Content.w, 70, 17, t.onBack, Align::Right, Plain, 500);

        list_.view = {424, 100, 830, 556};
        list_.itemHeight = 80;
        if (client.loading() || !client.error().empty() || client.games().empty()) {
            const SDL_Rect box{424, 100, 830, 553};
            const SDL_Color word = tile(app, box, t.card);
            app.gfx.paragraph(client.loading() ? "Chargement des parties..." : !client.error().empty() ? client.error() : "Aucune partie ici",
                              box.x + 32, box.y + 32, box.w - 64, 54, word, 200, Align::Left, Title);
        } else {
            app.gfx.clip(&list_.view);
            for (int i = 0; i < static_cast<int>(client.games().size()); ++i) {
                if (list_.visible(i)) drawGame(app, client.games()[i], profile.username, list_.item(i), i == list_.focus);
            }
            app.gfx.clip(nullptr);
            list_.drawBar(app, static_cast<int>(client.games().size()));
        }
        std::vector<Hint> commands{{Action::Confirm, "Revoir"}};
        if (client.month() >= 0 && last > 0) commands.push_back({Action::L, "Mois"});
        commands.push_back({Action::X, client.month() < 0 ? "Terminées" : "En cours"});
        commands.push_back({Action::Y, "Autre joueur"});
        commands.push_back({Action::Back, "Retour"});
        footer(app, commands, Content.x);
    }

private:
    // Le chat dit le pseudo, ses classements à côté, puis les parties du mois.
    void drawTall(App& app, const chesscom::Profile& profile) {
        const Theme& t = app.theme();
        const chesscom::Client& client = app.chesscom;
        title(app, "Chess.com");
        backButton(app);
        std::string about = profile.title + (profile.title.empty() || profile.name.empty() ? "" : " ") + profile.name;
        if (profile.country.size() == 2 && profile.country != "XX") about += (about.empty() ? "" : ", ") + profile.country;
        band.under = 100;
        column(app, "chat/vus", {upper(profile.username), Jaw::Grin, 198, 60}, about.empty() ? profile.username : about, "");
        const int top = band.low, cell = (ScreenWidth - 16 - band.left - 4) / 2;
        for (int i = 0; i < std::min(4, static_cast<int>(profile.ratings.size())); ++i) {
            const chesscom::Rating& rating = profile.ratings[static_cast<std::size_t>(i)];
            const SDL_Rect rect{band.left + i % 2 * (cell + 4), top + i / 2 * 48, cell, 44};
            const SDL_Color ink = tile(app, rect, t.deep);
            app.gfx.middle(rating.name, rect.x + 10, rect.y + 22, 16, ink, Align::Left, Plain, cell - 90);
            app.gfx.middle(std::to_string(rating.last), rect.x + rect.w - 10, rect.y + 22, 28, t.accent, Align::Right, Title, 70);
        }
        const int last = static_cast<int>(client.months().size()) - 1;
        const std::string month = client.month() < 0 ? tr("Parties en cours") : say("Parties de {0}", {chesscom::monthText(client.months()[client.month()])});
        for (int k = 0; k < 2 && client.month() >= 0 && last > 0; ++k) {
            const SDL_Rect arrow{k == 0 ? 16 : ScreenWidth - 80, Content.y, 64, 60};
            const bool able = k == 0 ? client.month() > 0 : client.month() < last;
            const SDL_Color ink = tile(app, arrow, t.deep);
            chevron(app, arrow.x + 32.0F, arrow.y + 30.0F, 10, able ? ink : mix(t.deep, ink, 0.35F), k == 0);
            if (able) app.actionZone(arrow, k == 0 ? Action::L : Action::R);
        }
        app.gfx.middle(month, ScreenWidth / 2, Content.y + 20, 21, t.onBack, Align::Center, Bold, 380);
        if (!client.loading() && client.error().empty()) app.gfx.middle(plural(client.games().size(), "partie", "parties"), ScreenWidth / 2, Content.y + 45, 17, t.onBack, Align::Center, Plain, 380);
        list_.view = {16, Content.y + 70, 528, ScreenHeight - SafeBottom - 78 - Content.y - 70};
        list_.itemHeight = 88;
        if (client.loading() || !client.error().empty() || client.games().empty()) {
            const SDL_Color word = tile(app, {16, list_.view.y, 528, 150}, t.card);
            app.gfx.paragraph(client.loading() ? "Chargement des parties..." : !client.error().empty() ? client.error() : "Aucune partie ici", 40, list_.view.y + 26, 480, 38, word, 110, Align::Left, Title);
        } else {
            {
                const Gfx::Clipped clipped(app.gfx, list_.view);
                for (int i = 0; i < static_cast<int>(client.games().size()); ++i) if (list_.visible(i)) drawTallGame(app, client.games()[i], profile.username, list_.item(i));
            }
            list_.drawBar(app, static_cast<int>(client.games().size()));
        }
        footer(app, {{Action::X, client.month() < 0 ? "Terminées" : "En cours"}, {Action::Y, "Autre joueur"}});
    }

    static void drawTallGame(App& app, const chesscom::Game& game, const std::string& user, const SDL_Rect& rect) {
        const SDL_Color ink = tile(app, rect, app.theme().card);
        const bool white = game.playedWhite(user);
        const int middle = rect.y + rect.h / 2, right = rect.x + rect.w - 16;
        if (game.ongoing) eye(app, {rect.x + 12, middle - 17, 58, 34}, true, ink, app.theme().card);
        else result(app, {rect.x + 12, middle - 17, 58, 34}, game.score(user));
        app.gfx.circle(rect.x + 90, rect.y + 27, 10, ink);
        if (white) app.gfx.circle(rect.x + 90, rect.y + 27, 7, ink::Cream);
        const int rating = white ? game.blackRating : game.whiteRating;
        const int width = app.gfx.middle(white ? game.black : game.white, rect.x + 110, rect.y + 26, 31, ink, Align::Left, Title, 230);
        if (rating > 0) app.gfx.middle(std::to_string(rating), rect.x + 120 + width, rect.y + 28, 17, ink, Align::Left, Bold);
        const std::string reason = game.ongoing ? "À suivre sur chess.com" : chesscom::resultText(game.whiteResult == "win" ? game.blackResult : game.whiteResult);
        app.gfx.middle(reason, rect.x + 82, rect.y + 58, 17, ink, Align::Left, Plain, 250);
        app.gfx.middle(chesscom::timeText(game), right, rect.y + 27, 17, ink, Align::Right, Bold, 110);
        app.gfx.middle(chesscom::dateText(game.endTime), right, rect.y + 58, 17, ink, Align::Right, Plain, 150);
    }

    void drawWelcome(App& app) {
        const Theme& t = app.theme();
        const chesscom::Client& client = app.chesscom;
        const bool missing = app.settings.chesscomUser.empty(), failed = !client.error().empty();
        if (tall()) title(app, "Chess.com"), band.wanted = 380 + 74;
        column(app, failed ? "chat/las" : missing ? "chat/vus" : "chat/bas", {failed ? upper(tr("Raté")) : missing ? "CHESS.COM" : upper(tr("Hum...")), failed ? Jaw::Pout : missing ? Jaw::Grin : Jaw::Flat},
               missing ? "Lecture seule" : app.settings.chesscomUser, tall() && missing ? "Votre pseudo suffit, sans mot de passe." : "Données publiques en lecture seule");
        if (!tall()) title(app, "Chess.com", Content.x);
        const SDL_Rect box = tall() ? SDL_Rect{16, Content.y, 528, std::min(380, bottomButtonTop() - 16 - Content.y)} : SDL_Rect{424, 100, 830, 420};
        const int pad = tall() ? 24 : 34;
        const SDL_Color ink = tile(app, box, t.card);
        const SDL_Rect logo = tall() ? SDL_Rect{box.x + box.w - 96, box.y + 22, 76, 76} : SDL_Rect{box.x + box.w - 128, box.y + 28, 100, 100};
        app.gfx.image("menu/chesscom", logo);
        int y = box.y + 34;
        y += app.gfx.paragraph(missing ? "Retrouvez votre compte chess.com" : failed ? "Impossible d'ouvrir ce profil" : "Chargement du profil...", box.x + pad, y, tall() ? 390 : 630, tall() ? 46 : 64, ink, 190, Align::Left, Title) + 20;
        if (failed) y += app.gfx.paragraph(tr(client.error()) + " (" + app.settings.chesscomUser + ")", box.x + pad, y, box.w - 2 * pad, 20, inkOf(t, Danger), 80) + 12;
        else if (missing) y += app.gfx.paragraph("Indiquez seulement votre pseudo : classements, parties et bilan complet.", box.x + pad, y, box.w - 2 * pad, 20, ink, 56) + 12;
        y += app.gfx.paragraph("Chess.com ne laisse aucune application tierce jouer des coups.", box.x + pad, y, box.w - 2 * pad, 18, ink, 48) + 4;
        app.gfx.paragraph("Pour affronter quelqu'un en ligne, passez par Lichess depuis l'accueil.", box.x + pad, y, box.w - 2 * pad, 18, ink, 48);
        if (tall()) {
            if (missing || failed) bottomButton(app, missing ? "Saisir mon pseudo" : "Réessayer", 1);
            if (failed) hints(app, {16, bottomButtonTop() - 62, 528, 28}, {{Action::Y, "Changer de pseudo"}}, t.onBack);
            backButton(app);
            return;
        }
        if (missing || failed) {
            const SDL_Rect go{424, 530, 830, 126};
            const SDL_Color word = tile(app, go, t.accent);
            app.gfx.middle(missing ? "Saisir mon pseudo" : "Réessayer", go.x + 34, go.y + 63, 66, word, Align::Left, Title, 660);
            key(app, "A", go.x + go.w - 62, go.y + 63, 28, t.deep, t.onDeep);
            app.zone(go, 1);
        }
        footer(app, {{Action::Confirm, "Valider"}, {Action::Y, "Changer de pseudo"}, {Action::Back, "Retour"}}, Content.x);
    }

    static void drawGame(App& app, const chesscom::Game& game, const std::string& user, const SDL_Rect& rect, bool focused) {
        const SDL_Color ink = choice(app, rect, focused);
        const bool white = game.playedWhite(user);
        const int middle = rect.y + rect.h / 2;
        if (game.ongoing) eye(app, {rect.x + 14, middle - 18, 62, 36}, true, ink, focused ? app.theme().accent : app.theme().card);
        else result(app, {rect.x + 14, middle - 18, 62, 36}, game.score(user));
        app.gfx.circle(rect.x + 100, middle, 12, ink);
        if (white) app.gfx.circle(rect.x + 100, middle, 9, ink::Cream);
        const int rating = white ? game.blackRating : game.whiteRating;
        const int width = app.gfx.middle(white ? game.black : game.white, rect.x + 134, rect.y + 26, 36, ink, Align::Left, Title, 330);
        if (rating > 0) app.gfx.middle(std::to_string(rating), rect.x + 134 + width + 12, rect.y + 28, 18, ink, Align::Left, Bold);
        const std::string reason = game.ongoing ? "À suivre sur chess.com" : chesscom::resultText(game.whiteResult == "win" ? game.blackResult : game.whiteResult);
        app.gfx.middle(reason, rect.x + 134, rect.y + 54, 18, ink, Align::Left, Plain, 440);
        app.gfx.middle(chesscom::timeText(game), rect.x + rect.w - 20, rect.y + 24, 18, ink, Align::Right, Bold, 220);
        app.gfx.middle(chesscom::dateText(game.endTime), rect.x + rect.w - 20, rect.y + 50, 18, ink, Align::Right, Plain, 220);
    }

    void askUser(App& app) {
        app.askText("Pseudo chess.com", "Votre pseudo public, sans mot de passe.", app.settings.chesscomUser, 50, false,
                    [this, &app](const std::string& value) {
                        const std::string user = chesscom::normalizeUsername(value);
                        if (user.empty()) return app.toast("Ce pseudo n'est pas valide");
                        app.settings.chesscomUser = user;
                        app.settings.save();
                        list_.reset();
                        app.chesscom.open(user);
                    });
    }

    ScrollList list_;
    bool opened_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeChessComScreen() { return std::make_unique<ChessComScreen>(); }
