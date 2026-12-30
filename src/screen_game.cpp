// Partie locale : contre un bot ou à deux.
#include "board_view.hpp"
#include "bot.hpp"
#include "clock.hpp"
#include "live_review.hpp"
#include "online.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cmath>

namespace {

using chess::Color;

class GameScreen : public Screen {
public:
    explicit GameScreen(const GameSetup& setup) : setup_(setup), profile_(botByKey(setup.opponent)), record_(setup.start), clock_(setup.seconds, setup.increment) {
        board_.flipped = !setup.autoRotate && setup.human == Color::Black;
        board_.cursor = board_.flipped ? 52 : 12;
        board_.turning = setup.autoRotate && !setup.bot;
        status_ = record_.status();
        line_ = profile_.hello;
        helped_ = setup.training;  // une partie aidée ne compte pas comme une victoire
        if (setup.training) {
            moves_.badge = [this](std::size_t index) -> const char* {
                const ReviewedMove* move = judging_ ? live_.move(index) : nullptr;
                return move == nullptr ? nullptr : qualityInfo(move->quality).key;
            };
        }
    }

    explicit GameScreen(const SavedGame& saved) : GameScreen(saved.setup) {
        record_ = saved.record;
        clock_.restore(saved.left[0], saved.left[1]);
        status_ = record_.status();
        helped_ = helped_ || saved.helped;
    }

    void update(App& app, const Input& raw) override {
        if (!started_) {
            started_ = true;
            if (setup_.bot) greet(app, setup_.opponent, 120);
            app.audio.play(setup_.bot ? "depart" : "debut", 1, 1, setup_.bot ? 950 : 0);
        }
        Input input = raw;
        if (setup_.training) updateAids(app, input);
        runClock(app);
        if (trial_) return weigh(app, input);
        const bool over = status_.result != chess::Result::Ongoing;
        if (setup_.twoPads && !yours(app, input, over)) return leave(app, input.player);
        if (input.action == Action::Plus) return leave(app, input.player);
        if (input.action == Action::Back) {
            if (input.direct || !board_.cancel()) leave(app, input.player);
            return;
        }
        // Dans les coups passés, gauche et droite les parcourent ; toucher l'échiquier revient à la partie.
        if (!record_.atEnd() && !over) {
            const SDL_Point point{input.x, input.y};
            if (input.action == Action::Left) input.action = Action::L;
            else if (input.action == Action::Right) input.action = Action::R;
            else if (input.action == Action::X || input.action == Action::Confirm || (input.tapped && SDL_PointInRect(&point, &board_.rect))) input = Input{}, input.action = Action::ZR;
        }
        if (browse(record_, input.action)) {
            board_.clearPremoves();
            return refresh(app);
        }
        if (input.action == Action::Y && posterUp(app)) poster_ = false;
        else if (input.action == Action::Y) board_.flipped = !board_.flipped;
        if (input.action == Action::Minus && canResign()) return askResign(app, input.player);
        if (input.action == Action::X) return over ? review(app) : undo(app);
        if (posterUp(app)) {
            if (!told_) {  // ce que la partie a fait gagner se fête ici ; le reste attendra le menu
                told_ = true;
                gatherNews(app);
                std::stable_sort(app.news.begin(), app.news.end(), [](const News& a, const News& b) { return (a.success >= 0) > (b.success >= 0); });
                for (auto one = app.news.begin(); one != app.news.end() && news_.size() < 2;) {
                    if (one->name.empty()) ++one;
                    else news_.push_back(*one), one = app.news.erase(one);
                }
                if (!news_.empty()) app.audio.play("etoile", 1, 1.26F, 500);
            }
            // L'affiche de fin couvre le plateau.
            if (input.action == Action::Confirm) again(app);
            return refresh(app);
        }
        if (const auto ply = moves_.update(app, input, record_)) {
            board_.clearPremoves();
            record_.goTo(*ply);
        }
        if (over && record_.atEnd()) {
            const int touched = input.tapped ? app.hit(input.x, input.y) : -1;
            if (touched == ReviewZone) return review(app);
            if (input.action == Action::Confirm) return again(app);
        }

        const bool live = record_.atEnd() && !over;
        const bool humanTurn = !setup_.bot || record_.last().sideToMove == setup_.human;
        if (const auto move = board_.update(app, input, live && (humanTurn || board_.premover))) {
            if (aid(app, AidWarning) && chess::legalMoves(record_.last()).size() > 1) return consider(app, *move);
            play(app, *move);
        }
        else if (live && !humanTurn) botTurn(app);
        refresh(app);
        if (live && !humanTurn && !board_.premoves().empty() && record_.last().sideToMove == setup_.human) playPremove(app);
    }

    void draw(App& app) override {
        if (posterUp(app)) return drawPoster(app);
        board_.draw(app, !trial_);
        const bool over = status_.result != chess::Result::Ongoing, ended = over && record_.atEnd();
        if (tall() && !setup_.training) drawTall(app, over, ended);
        else if (setup_.training) drawTraining(app, ended);
        else if (setup_.bot) drawAgainst(app, over, ended);
        else drawTogether(app, over, ended);
        drawKeys(app, over, ended);
    }

    const GameRecord* record() const override { return &record_; }
    bool twoPads() const override { return setup_.twoPads; }

private:
    static constexpr int ReviewZone = 500, AidZone = 600, BestZone = 620, TakeBackZone = 630;
    int &Left = PanelLeft, &Right = PanelRight;

    // --- À la verticale : l'adversaire au-dessus de l'échiquier, le reste sous le pouce.
    void drawTall(App& app, bool over, bool ended) {
        const Theme& t = app.theme();
        const int rest = place.keys - ScreenWidth, foot = setup_.bot ? 118 : std::clamp(rest / 2 + 20, 150, 210);
        place.stage = std::clamp(rest - foot, SafeTop + 84, setup_.bot ? SafeTop + 262 : SafeTop + 190);
        place.board = {0, place.stage, ScreenWidth, ScreenWidth};
        board_.rect = place.board;
        app.gfx.fill({0, 0, ScreenWidth, ScreenHeight}, t.deep);
        board_.draw(app, false);
        const Color low = board_.flipped ? Color::Black : Color::White, high = board_.flipped ? Color::White : Color::Black;
        const SDL_Rect scene{0, 0, ScreenWidth, place.stage};
        const int base = place.stage;
        if (setup_.bot) {
            const Color foe = setup_.human == Color::White ? Color::Black : Color::White;
            const SDL_Color ground = groundOf(app, profile_.key), ink = inkOn(app, ground);
            const std::string move = lastMove(app, foe), name = shortName(profile_.name);
            stage(app, scene, ground, std::string("bot/") + profile_.key, move.empty() ? upper(name) : move + " !");
            const bool roomy = place.stage - SafeTop > 130;
            if (roomy) app.gfx.middle(name, 20, base - 74, 38, ink, Align::Left, Title, 150);
            else if (!clock_.on()) app.gfx.middle(name, ScreenWidth - 20, base - 38, 38, ink, Align::Right, Title, 150);  // « Quitter » prend la gauche
            if (roomy) app.gfx.middle(std::to_string(profile_.elo), 20, base - 44, 20, ink, Align::Left, Bold, 120);
            captures(app, 16, base - 32, 176, foe, record_.shown());
            if (clock_.on()) clockTag(app, {ScreenWidth - 138, base - 56, 122, 46}, info(foe, over));
            else if (roomy) {
                std::string words = say("« {0} »", {tr(line_)});
                for (const auto& [from, to] : {std::pair<std::string, std::string>{"« ", "«\u00a0"}, {" »", "\u00a0»"}}) if (const auto at = words.find(from); at != std::string::npos) words.replace(at, from.size(), to);  // les guillemets restent collés
                const int height = std::min(place.stage - SafeTop - 24, app.gfx.paragraphHeight(words, 142, 19));
                app.gfx.paragraph(words, ScreenWidth - 158, base - 14 - height, 142, 19, ink, height + 4, Align::Right);
            }
        } else {
            const auto side = [&](Color color, const SDL_Rect& rect, SDL_Color ground) {
                PlayerInfo player = info(color, over);
                const std::string move = lastMove(app, color), white = color == Color::White ? "blanc-" : "";
                stage(app, rect, ground, "court/" + white + (player.active ? "vus" : "dor"), clock_.on() ? player.clock : !move.empty() ? move : tr(color == setup_.human ? "J1" : "J2"), player.active ? Jaw::Grin : Jaw::Flat);
                const int y = rect.y + rect.h;
                const bool shallow = rect.y == 0 && rect.h - SafeTop < 150;  // la flèche de retour prend la gauche
                app.gfx.middle(player.name, shallow ? ScreenWidth - 20 : 20, y - (shallow ? 28 : 56), 36, inkOn(app, ground), shallow ? Align::Right : Align::Left, Title, 150);
                captures(app, 16, y - 34, 180, color, record_.shown());
            };
            side(high, scene, app.theme().foe);
            side(low, {0, base + ScreenWidth, ScreenWidth, foot - 56}, t.accent);
        }
        const int y = base + ScreenWidth + (setup_.bot ? 0 : foot - 56);
        if (ended) {
            const SDL_Rect go{16, y + (setup_.bot ? 54 : 4), ScreenWidth - 32, setup_.bot ? 58 : 48};
            if (setup_.bot) app.gfx.middle(statusText(true), 20, y + 28, 32, t.accent, Align::Left, Title, ScreenWidth - 40);
            const SDL_Color word = tile(app, go, t.accent);
            app.gfx.middle("Bilan complet", go.x + go.w / 2, go.y + go.h / 2, 34, word, Align::Center, Title, go.w - 40);
            app.zone(go, ReviewZone);
            return;
        }
        if (setup_.bot) {
            const int right = clock_.on() ? 150 : 200;
            app.gfx.middle(statusText(false), 20, y + 30, 38, t.onDeep, Align::Left, Title, ScreenWidth - 40 - right);
            if (clock_.on()) clockTag(app, {ScreenWidth - 138, y + 7, 122, 46}, info(setup_.human, over));
            else tallCaptures(app, y + 14);
        }
        moves_.view = {8, y + (setup_.bot ? 60 : 4), ScreenWidth - 8, 48};
        moves_.draw(app, record_);
    }

    // Ses prises, rangées contre le bord droit.
    void tallCaptures(App& app, int y) {
        static const int initial[7] = {0, 8, 2, 2, 2, 1, 1};
        const Color foe = setup_.human == Color::White ? Color::Black : Color::White;
        int count[7]{}, total = 0;
        for (const chess::Piece& piece : record_.shown().squares) if (piece.color == foe) ++count[static_cast<int>(piece.type)];
        for (int type = 1; type <= 5; ++type) total += std::max(0, initial[type] - count[type]);
        if (total > 0) captures(app, ScreenWidth - 16 - std::min(200, 26 + 22 * (total - 1) + 46), y, 200, setup_.human, record_.shown());
    }

    // --- Affichage
    void drawKeys(App& app, bool over, bool ended) {
        std::vector<Hint> commands;
        if (warning_ && Web) commands = {{Action::Back, "Annuler"}};
        else if (warning_) commands = {{Action::Confirm, "Choisir"}, {Action::Back, "Annuler"}};
        else if (ended) commands = {{Action::Confirm, "Rejouer"}, {Action::X, "Bilan"}, {Action::Y, "Retourner"}, {Action::L, "Reculer"}, {Action::Back, "Quitter"}};
        else if (!record_.atEnd()) {
            // On regarde un coup passé : rien ne s'annule, on revient à la partie.
            commands = {{Action::ZR, "Dernier coup"}, {Action::L, "Reculer"}, {Action::R, "Avancer"}, {Action::Back, "Quitter"}};
            if (over) commands.insert(commands.end() - 1, {Action::X, "Bilan"});
            else commands.insert(commands.end() - 1, {Action::Y, "Retourner"});
        } else {
            if (setup_.training && Web) commands = {{Action::X, "Annuler"}, {Action::Y, "Retourner"}, {Action::Back, "Quitter"}};
            else if (setup_.training) commands = {{Action::X, "Annuler"}, {Action::Minus, "Aides"}, {Action::Y, "Retourner"}, {Action::Back, "Quitter"}};
            else if (canResign()) commands = {{Action::X, "Annuler"}, {Action::Y, "Retourner"}, {Action::Minus, "Abandonner"}, {Action::Back, "Quitter"}};
            else commands = {{Action::Y, "Retourner"}, {Action::Back, "Quitter"}};
            if (record_.size() > 0) commands.insert(commands.begin(), {Action::L, "Reculer"});
        }
        keys(app, commands, ended || warning_ || (!record_.atEnd() && !trial_));
    }

    std::string subject(const App& app) const {
        const std::string opening = openingLabel(app, record_);
        return !opening.empty() ? opening : setup_.chess960 ? say("Chess960, position {0}", {std::to_string(setup_.startNumber)}) : std::string{};
    }

    // Le dernier coup joué par ce camp, tel que son chat l'annonce.
    std::string lastMove(const App& app, Color color) const {
        for (std::size_t ply = record_.view(); ply > 0 && ply + 2 > record_.view(); --ply) {
            if (record_.at(ply - 1).sideToMove == color) return app.san(record_.sans()[ply - 1]);
        }
        return {};
    }

    void drawAgainst(App& app, bool over, bool ended) {
        const Theme& t = app.theme();
        const Color foe = setup_.human == Color::White ? Color::Black : Color::White;
        const PlayerInfo bot = info(foe, over), human = info(setup_.human, over);
        const SDL_Color ground = groundOf(app, profile_.key);
        const std::string move = lastMove(app, foe), name = profile_.name;
        stage(app, {SidePanel.x, 0, SidePanel.w, 385}, ground, std::string("bot/") + profile_.key, move.empty() ? upper(shortName(name)) : move + " !");
        corner(app, SidePanel.x + 20, 322, shortName(name), std::to_string(profile_.elo), inkOn(app, ground), Align::Left, 116);
        if (clock_.on()) clockTag(app, {SidePanel.x + SidePanel.w - 134, 322, 118, 48}, bot);

        const SDL_Color ink = tile(app, {SidePanel.x, 385, SidePanel.w, KeysTop - 385}, t.deep);
        const int room = ended ? 74 : clock_.on() ? 104 : 152;
        const int used = app.gfx.paragraph(statusText(ended), Left, 396, 236, 88, ended ? t.accent : ink, room, Align::Left, Title);
        if (ended) {
            const SDL_Rect go{Left, 404 + used + 14, 236, 60};
            const SDL_Color word = tile(app, go, t.accent);
            app.gfx.middle("Bilan complet", go.x + 118, go.y + 30, 34, word, Align::Center, Title, 216);
            app.zone(go, ReviewZone);
        } else if (clock_.on()) {
            clockTag(app, {Left, 516, 130, 48}, human);
        }
        const std::string about = subject(app);
        const int lines = about.empty() ? 0 : app.gfx.paragraph(about, 1006, 404, Right - 1006, 17, t.soft, 44);
        moves_.view = {982, 410 + lines, Right - 982 + 12, 156 - lines};
        moves_.draw(app, record_);
        app.gfx.middle(say("« {0} »", {tr(line_)}), Left, 588, 18, t.soft, Align::Left, Plain, Right - Left);
        captures(app, Left, 599, 240, setup_.human, record_.shown());
        captures(app, 1006, 599, Right - 1006, foe, record_.shown());
    }

    void drawTogether(App& app, bool over, bool ended) {
        const Theme& t = app.theme();
        const Color low = board_.flipped ? Color::Black : Color::White, high = board_.flipped ? Color::White : Color::Black;
        const auto show = [&](Color color, const SDL_Rect& rect, SDL_Color ground) {
            PlayerInfo player = info(color, over);
            const std::string move = lastMove(app, color);
            playerStage(app, rect, player, ground, clock_.on() ? player.clock : !move.empty() ? move : color == setup_.human ? tr("J1") : tr("J2"));
        };
        show(high, {SidePanel.x, 0, SidePanel.w, 236}, app.theme().foe);
        show(low, {SidePanel.x, 386, SidePanel.w, KeysTop - 386}, t.accent);
        app.gfx.round({SidePanel.x, 236, SidePanel.w, 150}, 0, t.deep);
        const int used = app.gfx.paragraph(statusText(ended), Left, 246, 250, 44, t.accent, ended ? 82 : 56, Align::Left, Title);
        if (!ended) app.gfx.paragraph(subject(app), Left, 264 + used, 250, 16, t.soft, 82 - used);
        if (ended) {
            const SDL_Rect go{Left, 334, 236, 42};
            const SDL_Color word = tile(app, go, t.accent);
            app.gfx.middle("Bilan complet", go.x + 118, go.y + 21, 28, word, Align::Center, Title, 216);
            app.zone(go, ReviewZone);
        } else {
            captures(app, Left, 346, 236, low, record_.shown());
        }
        captures(app, 1006, 346, Right - 1006, high, record_.shown());
        moves_.view = {982, 238, Right - 982 + 12, 106};
        moves_.draw(app, record_);
    }

    // --- Affiche de fin : le vainqueur remplit l'écran, une fois le dernier coup vu.
    bool posterUp(const App& app) const {
        return poster_ && !setup_.training && status_.result != chess::Result::Ongoing && record_.atEnd() && app.now() - turnAt_ > 1400 + falling() && !app.dialogOpen();
    }

    void drawPoster(App& app) {
        const Theme& t = app.theme();
        const bool draw = status_.result == chess::Result::Draw, white = status_.result == chess::Result::WhiteWins;
        const bool lost = setup_.bot && !draw && white != (setup_.human == Color::White);
        Poster end;
        switch (status_.reason) {
            case chess::EndReason::Checkmate: end.word = lost ? "Échec et mat" : "Chat et mat !"; break;
            case chess::EndReason::Stalemate: end.word = "Pat"; break;
            case chess::EndReason::Time: end.word = draw ? "Nulle" : "Temps écoulé"; break;
            case chess::EndReason::Resignation: end.word = lost ? "Abandon" : "Victoire !"; break;
            default: end.word = "Nulle"; break;
        }
        end.word = upper(tr(end.word));
        end.jaw = draw ? Jaw::Flat : Jaw::Grin;
        end.ground = draw ? app.theme().foe : lost ? groundOf(app, profile_.key) : t.accent;
        end.cat = lost ? std::string("bot/") + profile_.key : draw ? "chat/las" : !setup_.bot && white ? "blanc/joi" : "chat/joi";
        end.left = draw ? tr("Partie nulle") : lost ? say("{0} gagne", {shortName(profile_.name)}) : setup_.bot ? tr("Vous gagnez") : tr(white ? "Les Blancs gagnent" : "Les Noirs gagnent");
        end.leftText = setup_.bot ? say("« {0} »", {tr(line_)}) : tr(endText(status_));
        end.right = plural((record_.size() + 1) / 2, "coup", "coups");
        end.rightText = subject(app);
        end.news = news_;
        poster(app, end, {{Action::Confirm, "Revanche"}, {Action::X, "Bilan complet"}, {Action::Y, "Voir le plateau"}, {Action::Back, "Menu"}});
    }

    // Chacun sa manette : seul le joueur au trait déplace le curseur et ses pièces. Le tactile et les
    // autres boutons restent à tous. false : l'adversaire demande à quitter.
    bool yours(App& app, Input& input, bool over) {
        const bool ready = app.padsReady();
        if (ready != padsReady_) {
            padsReady_ = ready;
            app.toast(ready ? "Les deux manettes sont prêtes" : "Manette déconnectée : reconnectez-la, ou jouez au tactile");
        }
        const int turn = record_.last().sideToMove == setup_.human ? 1 : 2;
        if (over || !record_.atEnd() || input.player == 0 || input.player == turn) return true;
        if (input.action == Action::Back) return false;
        if (input.action == Action::Confirm) app.toast(say("C'est au joueur {0} de jouer", {std::to_string(turn)}));
        if (input.action == Action::Confirm || input.direction()) input.action = Action::None;
        return true;
    }

    // --- Pendule
    void runClock(App& app) {
        const Color side = record_.last().sideToMove;
        const bool running = status_.result == chess::Result::Ongoing && record_.size() > 0 && record_.atEnd();
        clock_.tick(app.now(), side, running);
        // Contre un bot, seule la pendule du joueur presse.
        lastSeconds(app, clock_.on() && running && (!setup_.bot || side == setup_.human) ? clock_.remaining(side) : 0, second_);
        if (!clock_.on() || !running || clock_.remaining(side) > 0) return;
        const Color other = side == Color::White ? Color::Black : Color::White;
        finish(app, chess::EndReason::Time, chess::canWinOnTime(record_.last(), other) ? winFor(other) : chess::Result::Draw);
    }

    // Fin décidée hors de l'échiquier : temps écoulé ou abandon.
    void finish(App& app, chess::EndReason reason, chess::Result result) {
        bot_.cancel();
        board_.clearPremoves();
        record_.goTo(record_.size());
        turnAt_ = app.now();
        status_.reason = reason;
        status_.result = result;
        app.saved.forget(SavedGames::slotOf(setup_));
        archive(app);
        soundEnd(app);
        if (setup_.bot && !setup_.training) react(app, false, false);
    }

    // Au mat, le roi tombe d'abord.
    Uint32 falling() const { return status_.reason == chess::EndReason::Checkmate ? 450 : 0; }

    // Les deux camps ont fini : le bot réagit, puis la musique arrive avec l'affiche.
    void soundEnd(App& app) {
        const bool draw = status_.result == chess::Result::Draw;
        const bool lost = setup_.bot && !draw && (status_.result == chess::Result::WhiteWins) != (setup_.human == Color::White);
        app.audio.play(draw ? "nulle" : lost ? "defaite" : "victoire", 1, 1, 1350 + static_cast<int>(falling()));
        if (setup_.bot && !setup_.training && !draw) app.audio.play(voiceOf(setup_.opponent) + (lost ? "-ricane" : "-decu"), 1, 1, falling() > 0 ? 1200 : 500);
        if (setup_.bot && !draw) app.feel(lost ? App::Mood::Laughing : App::Mood::Sorry, falling() > 0 ? 1200 : 500);
    }

    // Une pièce de prise ou de perdue pour rien, échange et reprise comptés : le bot ricane ou s'étonne, sans insister.
    void soundReaction(App& app, bool byBot) {
        static constexpr int values[7] = {0, 1, 3, 3, 5, 9, 0};  // rien, pion, cavalier, fou, tour, dame, roi
        const std::size_t ply = record_.size() - 1;
        const auto taken = [&](std::size_t i) {
            const chess::Position& before = record_.at(i);
            const chess::Move& move = record_.moves()[i];
            const int promoted = move.promotion == chess::PieceType::Empty ? 0 : values[static_cast<int>(move.promotion)] - 1;
            return promoted + (!chess::isCapture(before, move) ? 0 : std::max(1, values[static_cast<int>(before.squares[move.to].type)]));
        };
        if (spoken_ > 0 && ply < spoken_ + 8) return;
        const chess::Move& move = record_.moves()[ply];
        int gain = taken(ply) - (ply > 0 ? taken(ply - 1) : 0);
        for (const chess::Move& answer : chess::legalMoves(record_.last())) {
            if (answer.to != move.to) continue;
            gain -= std::max(1, values[static_cast<int>(record_.last().squares[move.to].type)]);
            break;
        }
        if (gain < 3) return;
        spoken_ = ply;
        app.audio.play(voiceOf(setup_.opponent) + (byBot ? "-ricane" : "-surpris"), 1, 1, 450);
        app.feel(byBot ? App::Mood::Laughing : App::Mood::Startled, 450);
    }

    // Range la partie finie dans l'historique.
    void archive(App& app) {
        if (archived_ != 0 || record_.size() < 2) return;
        FinishedGame game;
        game.kind = setup_.training ? FinishedGame::Training : setup_.bot ? FinishedGame::Bot : FinishedGame::Hotseat;
        if (setup_.bot) game.opponent = setup_.opponent;
        game.sided = setup_.bot;
        game.human = setup_.human;
        game.seconds = setup_.seconds;
        game.increment = setup_.increment;
        game.chess960 = setup_.chess960;
        game.startNumber = setup_.startNumber;
        game.start = chess::toFen(setup_.start);
        game.result = status_.result;
        game.reason = status_.reason;
        game.helped = helped_ || !(setup_.chess960 || record_.keyAt(0) == chess::positionKey(chess::initialPosition()));
        if (const Opening* opening = openingOf(app, record_)) {
            game.eco = opening->eco;
            game.opening = opening->name;
        }
        for (const chess::Move& move : record_.moves()) game.moves += (game.moves.empty() ? "" : " ") + chess::toUci(move);
        archived_ = app.history.add(std::move(game));
    }

    static chess::Result winFor(Color color) { return color == Color::White ? chess::Result::WhiteWins : chess::Result::BlackWins; }

    // Garde la partie en cours, ou l'oublie quand elle est finie ou revenue au départ.
    void keep(App& app) {
        if (!canResign()) return app.saved.forget(SavedGames::slotOf(setup_));
        app.saved.keep({setup_, record_, {clock_.remaining(Color::White), clock_.remaining(Color::Black)}, helped_, 0});
    }

    // --- Abandon
    bool canResign() const { return record_.size() > 0 && status_.result == chess::Result::Ongoing; }

    // À deux, chaque manette abandonne pour son joueur ; au tactile, c'est le joueur au trait qui abandonne.
    Color winnerIfResigned(int player) const {
        Color loser = record_.last().sideToMove;
        if (setup_.bot || (setup_.twoPads && player == 1)) loser = setup_.human;
        else if (setup_.twoPads && player == 2) return setup_.human;
        return loser == Color::White ? Color::Black : Color::White;
    }

    void askResign(App& app, int player) {
        const Color winner = winnerIfResigned(player);
        app.ask("Abandonner ?", setup_.bot ? say("{0} gagne la partie.", {profile_.name}) : winner == Color::White ? "Les Blancs gagnent la partie." : "Les Noirs gagnent la partie.",
                {"Continuer à jouer", "Abandonner la partie"},
                [this, &app, winner](int choice) { if (choice == 1) finish(app, chess::EndReason::Resignation, winFor(winner)); }, true);
    }

    std::string clockLabel(Color color) const {
        if (!clock_.on()) return {};
        const long left = clock_.remaining(color);
        // Les dixièmes comptent dans les dernières secondes.
        return left >= 10000 ? clockText(left) : "0:0" + std::to_string(left / 1000) + "." + std::to_string(left / 100 % 10);
    }

    // Un bot partage son temps sur la partie, et accélère quand il en manque.
    int botBudget() const {
        if (!clock_.on()) return Bot::MaxMilliseconds;
        const long left = clock_.remaining(record_.last().sideToMove);
        return static_cast<int>(std::clamp(left / 30 + clock_.increment() / 2, 60L, static_cast<long>(Bot::MaxMilliseconds)));
    }
    // Pause avant de jouer, pour laisser voir le coup précédent.
    Uint32 botPause(Uint32 usual) const { return std::min<Uint32>(usual, static_cast<Uint32>(botBudget())); }

    // --- Entraînement
    bool aid(const App& app, TrainAid which) const { return setup_.training && app.settings.trainAids[which]; }
    bool humanToMove() const {
        return !trial_ && record_.atEnd() && status_.result == chess::Result::Ongoing && (!setup_.bot || record_.last().sideToMove == setup_.human);
    }

    void updateAids(App& app, Input& input) {
        const auto toggle = [&](int index) {
            app.settings.trainAids[index] = !app.settings.trainAids[index];
            app.toggled(app.settings.trainAids[index]);
            app.settings.save();
        };
        const int touched = input.tapped ? app.hit(input.x, input.y) : -1;
        if (touched >= AidZone && touched < AidZone + AidCount) toggle(touched - AidZone);
        if (chip_ < 0) {
            if (input.action == Action::Minus) {
                chip_ = 0;
                input.action = Action::None;
            }
        } else if (input.action != Action::None) {
            // À la manette, « - » amène le curseur sur les aides.
            if (input.action == Action::Left) chip_ = (chip_ + AidCount - 1) % AidCount;
            else if (input.action == Action::Right) chip_ = (chip_ + 1) % AidCount;
            else if (input.action == Action::Confirm) toggle(chip_);
            else chip_ = -1;
            input.action = Action::None;
        }
        judging_ = aid(app, AidReview);
        if (setup_.bot && aid(app, AidPremoves)) {
            board_.premover = setup_.human;
        } else {
            board_.clearPremoves();
            board_.premover.reset();
        }
        board_.dots = aid(app, AidMoves);
        live_.update(record_, app.openings, aid(app, AidThreats) && humanToMove());
        if (touched >= BestZone && touched < BestZone + LiveReview::Lines && humanToMove() && aid(app, AidBest)) {
            const Evaluation* now = live_.position(record_.size());
            const std::size_t index = static_cast<std::size_t>(touched - BestZone);
            if (now != nullptr && index < now->lines.size()) play(app, now->lines[index].move);
        }
    }

    // --- Avertissement : le coup est posé, et vérifié avant de compter.
    void consider(App& app, const chess::Move& move) {
        const Evaluation* now = live_.position(record_.size());
        trial_ = std::make_unique<GameRecord>(record_);
        trial_->play(move);
        warning_.reset();
        insist_ = false;
        pickedAt_ = app.now();
        board_.badge.clear();
        board_.arrow.reset();
        board_.threat.reset();
        board_.attacked.clear();
        attackedKey_.clear();
        check_.ask(record_.last(), move, true, now == nullptr ? std::nullopt : std::optional(now->score));
        board_.show(app, *trial_);
    }

    void weigh(App& app, const Input& input) {
        if (input.action == Action::Plus) {
            takeBack(app);
            return leave(app, input.player);
        }
        if (input.action == Action::Back || input.action == Action::X) return takeBack(app);
        board_.show(app, *trial_);
        if (!warning_) {
            const auto verdict = check_.take();
            if (!verdict) return;
            if (verdict->loss < Blunder) return confirm(app);
            warning_ = verdict;
            board_.wrong = trial_->moves().back().to;
            board_.threat = verdict->reply;
            app.audio.play("menace", Telling);
            return;
        }
        if (input.direction()) {
            insist_ = !insist_;
            app.audio.play("cran", Telling);
        }
        const int touched = input.tapped ? app.hit(input.x, input.y) : -1;
        if (touched == TakeBackZone || (input.action == Action::Confirm && !insist_)) takeBack(app);
        else if (touched == TakeBackZone + 1 || input.action == Action::Confirm) confirm(app);
    }

    void closeTrial() {
        check_.cancel();
        trial_.reset();
        warning_.reset();
        board_.wrong = -1;
        board_.threat.reset();
    }

    void takeBack(App& app) {
        closeTrial();
        app.audio.play("annule", Quiet);
        board_.reset();
        refresh(app);
    }

    void confirm(App& app) {
        const chess::Move move = trial_->moves().back();
        closeTrial();
        play(app, move);
        turnAt_ = pickedAt_;  // la vérification compte dans la pause du bot
        refresh(app);
    }

    void drawWarning(App& app) {
        const Theme& t = app.theme();
        stage(app, sceneOf(250), ink::Red, "court/eff", upper(tr("Vraiment ?")), Jaw::Pout);
        below(app, 250);
        app.gfx.round({SidePanel.x, 250, SidePanel.w, KeysTop - 250}, 0, t.deep);
        app.gfx.middle(say("Attention à {0}", {app.san(trial_->sans().back())}), Left, 290, 44, t.onDeep, Align::Left, Title, Right - Left);
        app.gfx.paragraph(warning_->text, Left, 320, Right - Left, 20, t.onDeep, 50);
        if (warning_->reply) app.gfx.middle(say("Réponse : {0}", {app.san(chess::toSan(trial_->last(), *warning_->reply))}), Left, 382, 18, t.soft, Align::Left, Bold, Right - Left);
        static const char* const names[2] = {"Annuler ce coup", "Jouer quand même"};
        for (int i = 0; i < 2; ++i) {
            const SDL_Rect rect = tall() ? SDL_Rect{Left + i * ((Right - Left + 8) / 2), KeysTop - 74 - 76, (Right - Left - 8) / 2, 68} : SDL_Rect{Left, 408 + i * 70, Right - Left, 62};
            const bool on = insist_ == (i == 1);
            const SDL_Color ink = tile(app, rect, on ? t.accent : t.raised);
            app.gfx.middle(names[i], rect.x + (tall() ? 14 : 22), rect.y + rect.h / 2, tall() ? 32 : 38, ink, Align::Left, Title, rect.w - (tall() ? 28 : 96));
            if (on) key(app, "A", rect.x + rect.w - 40, rect.y + 31, 19, t.deep, t.onDeep);
            app.zone(rect, TakeBackZone + i);
        }
    }

    void playPremove(App& app) {
        if (const auto move = board_.takePremove(record_.last())) {
            play(app, *move);
            refresh(app);
        } else {
            app.toast("Pré-coup impossible : à vous de jouer");
        }
    }

    // Marques sur l'échiquier, selon les aides choisies.
    void mark(App& app) {
        board_.badge.clear();
        board_.arrow.reset();
        board_.threat.reset();
        const std::size_t view = record_.view();
        if (const ReviewedMove* move = view > 0 && judging_ ? live_.move(view - 1) : nullptr) board_.badge = qualityInfo(move->quality).key;
        const Evaluation* now = live_.position(view);
        if (aid(app, AidBest) && now != nullptr && (humanToMove() || !record_.atEnd())) board_.arrow = now->best;
        const bool danger = aid(app, AidThreats) && record_.atEnd() && status_.result == chess::Result::Ongoing;
        if (!danger) {
            board_.attacked.clear();
            attackedKey_.clear();
            return;
        }
        if (attackedKey_ != record_.keyAt(view)) {
            attackedKey_ = record_.keyAt(view);
            const Color side = setup_.bot ? setup_.human : record_.last().sideToMove;
            board_.attacked = attackedPieces(record_.last(), side == Color::White ? Color::Black : Color::White);
        }
        if (const auto threat = humanToMove() ? live_.threat(view) : std::nullopt) board_.threat = threat->move;
    }

    // Coup commenté : celui affiché, ou le dernier du joueur quand le bot a déjà répondu.
    std::optional<std::size_t> judged() const {
        std::size_t ply = record_.view();
        if (ply > 0 && record_.atEnd() && setup_.bot && status_.result == chess::Result::Ongoing && record_.at(ply - 1).sideToMove != setup_.human) --ply;
        return ply == 0 ? std::nullopt : std::optional(ply - 1);
    }

    // Le jugement, en scène ; dessous, la barre d'évaluation et l'explication. Renvoie le bas du texte.
    int drawVerdict(App& app, bool ended) {
        const Theme& t = app.theme();
        const SDL_Rect scene = sceneOf(250);
        const int first = tall() ? scene.h - 62 : 38;
        const auto index = judging_ ? judged() : std::nullopt;
        const ReviewedMove* move = index ? live_.move(*index) : nullptr;
        SDL_Color ground = app.theme().stage;
        if (move != nullptr) {
            const QualityInfo& info = qualityInfo(move->quality);
            ground = {info.r, info.g, info.b, 255};
            verdict(app, scene, move->quality);
            const bool black = setup_.bot && setup_.human == Color::Black;
            const int beside = besideButton(app, "Quitter"), wide = tall() ? std::min(138, scene.w / 2 - scene.h * 46 / 100 - beside) : 138;  // jusqu'au chat
            corner(app, scene.x + beside, first, scoreText(black ? -move->after : move->after), setup_.bot ? "pour vous" : "pour les Blancs", inkOn(app, ground), Align::Left, wide);
        } else {
            const bool mine = humanToMove();
            const std::string foe = setup_.bot ? lastMove(app, setup_.human == Color::White ? Color::Black : Color::White) : std::string{};
            stage(app, scene, ground, ended ? "court/joi" : mine ? "court/vus" : "court/bas", ended ? upper(tr("Fini !")) : mine ? (foe.empty() ? upper(tr("À vous")) : foe) : upper(tr("Hum...")),
                  mine || ended ? Jaw::Grin : Jaw::Flat);
        }
        if (setup_.bot) {
            std::string detail = std::to_string(profile_.elo);
            const double accuracy = judging_ ? live_.side(setup_.human).accuracy : 0;
            if (accuracy > 0) detail = say("Précision {0}", {std::to_string(std::lround(accuracy))});
            corner(app, scene.x + scene.w - 20, first, shortName(profile_.name), detail, inkOn(app, ground), Align::Right, 138);
        }
        below(app, 250);
        app.gfx.round({SidePanel.x, 250, SidePanel.w, KeysTop - 250}, 0, t.deep);
        if (!judging_) return 262;
        if (const Evaluation* now = live_.position(record_.view())) target_ = winChance(now->score);
        evalBar(app, 250, chance_, target_);
        if (move == nullptr) {
            const std::string text = index ? say("{0} : analyse en cours...", {app.san(record_.sans()[*index])}) : tr("Jouez : chaque coup sera jugé et expliqué ici.");
            app.gfx.middle(text, Left, 290, 19, t.onDeep, Align::Left, Plain, Right - Left);
            return 312;
        }
        app.gfx.middle(say(qualityInfo(move->quality).sentence, {app.san(record_.sans()[*index])}), Left, 286, 19, t.onDeep, Align::Left, Bold, Right - Left);
        const int room = std::min(std::clamp(AidsTop() - 420, 42, 66), AidsTop() - 302);  // deux ou trois lignes, selon l'écran
        if (room < 22) return 302;  // pas même une ligne entière
        int y = 302 + app.gfx.paragraph(move->comment, Left, 302, Right - Left, 17, t.onDeep, room) + 8;
        if (!isError(move->quality) || !move->best) return y;
        app.gfx.middle(say(humanToMove() ? "Meilleur : {0}. X pour l'annuler." : "Meilleur : {0}", {app.san(chess::toSan(record_.at(*index), *move->best))}),
                       Left, y + 11, 17, t.accent, Align::Left, Bold, Right - Left);
        y += 26;
        const int left = std::min(44, AidsTop() - 100 - y);
        if (!move->better.empty() && left >= 20) y += app.gfx.paragraph(move->better, Left, y, Right - Left, 17, t.onDeep, left) + 6;
        return y;
    }

    void drawBest(App& app, int y) {
        const Theme& t = app.theme();
        const Evaluation* now = live_.position(record_.view());
        const bool visible = humanToMove() || !record_.atEnd();
        const int width = (Right - Left - 16) / LiveReview::Lines;
        for (int i = 0; i < LiveReview::Lines; ++i) {
            const SDL_Rect rect{Left + i * (width + 8), y, width, 46};
            const SDL_Color ink = tile(app, rect, i == 0 ? Good : t.raised);
            if (!visible || now == nullptr || i >= static_cast<int>(now->lines.size())) {
                app.gfx.middle(visible && now == nullptr ? "..." : "−", rect.x + width / 2, rect.y + 23, 22, ink, Align::Center, Bold);
                continue;
            }
            const chess::RootMove& line = now->lines[i];
            const int score = record_.shown().sideToMove == Color::White ? line.score : -line.score;
            app.gfx.middle(app.san(chess::toSan(record_.shown(), line.move)), rect.x + 14, rect.y + 23, 32, ink, Align::Left, Title, 84);
            app.gfx.middle(scoreText(score), rect.x + width - 12, rect.y + 23, 17, ink, Align::Right, Bold);
            app.zone(rect, BestZone + i);
        }
    }

    // La phrase du moment, et la couleur de sa bande.
    std::pair<std::string, SDL_Color> situation(App& app, bool ended) const {
        const Theme& t = app.theme();
        if (trial_) return {tr("Le chat vérifie votre coup..."), t.raisedToo};
        if (ended || !record_.atEnd()) return {statusText(ended), ended ? t.accent : t.raisedToo};
        if (!board_.premoves().empty()) {
            std::string text;
            for (std::size_t i = 0; i < board_.premoves().size(); ++i) {
                const chess::Move& move = board_.premoves()[i];
                text += (i == 0 ? "" : ", ") + chess::squareName(move.from) + "-" + chess::squareName(move.to);
            }
            return {say(board_.premoves().size() > 1 ? "Pré-coups : {0}  (B annule)" : "Pré-coup : {0}  (B annule)", {text}), rgb(0x8fb4ff)};
        }
        if (status_.inCheck || !humanToMove()) return {statusText(false), t.raisedToo};
        if (!aid(app, AidThreats)) return {statusText(false), t.raisedToo};
        if (const auto threat = live_.threat(record_.size())) {
            const std::string san = app.san(chess::toSan(passed(record_.last()), threat->move));
            const std::string text = !chess::isMate(threat->score) ? say("Menace : {0}", {san})
                : say("Menace : {0}, mat en {1}", {san, std::to_string(std::max(1, chess::mateIn(threat->score)))});
            return {text, ink::Red};
        }
        if (!board_.attacked.empty()) return {say("Pièce attaquée en {0}", {chess::squareName(board_.attacked.front())}), ink::Red};
        return {live_.threatKnown(record_.size()) ? say("{0}, {1}", {statusText(false), "aucune menace"}) : statusText(false), t.raisedToo};
    }

    void drawTraining(App& app, bool ended) {
        if (warning_) drawWarning(app);
        else drawAdvice(app, ended);
        drawAids(app);
    }

    void drawAdvice(App& app, bool ended) {
        const Theme& t = app.theme();
        int y = drawVerdict(app, ended);
        if (ended) {
            const SDL_Rect go{Left, y, Right - Left, 46};
            const SDL_Color word = tile(app, go, t.accent);
            app.gfx.middle("Bilan complet de la partie", go.x + 18, go.y + 23, 30, word, Align::Left, Title, go.w - 36);
            app.zone(go, ReviewZone);
            y += 54;
        } else if (aid(app, AidBest) && y + 52 <= AidsTop()) {
            drawBest(app, y);
            y += 54;
        }
        if (y + 42 > AidsTop()) return;  // un petit écran garde l'essentiel
        const auto [text, color] = situation(app, ended);
        const SDL_Rect strip{Left, y, Right - Left, 40};
        const SDL_Color ink = tile(app, strip, color);
        app.gfx.middle(text, strip.x + 14, strip.y + 20, 18, ink, Align::Left, Bold, strip.w - 28);
        y += 44;
        moves_.view = {Left - 12, y, Right - Left + 24, AidsTop() - 4 - y};
        moves_.draw(app, record_);
    }

    static int AidsTop() { return KeysTop - 74; }

    void drawAids(App& app) {
        const Theme& t = app.theme();
        static const char* names[AidCount] = {"Bilan", "Coups", "Menaces", "Conseils", "Pré-coups", "Gaffes"};
        for (int i = 0; i < AidCount; ++i) {
            const int x0 = SidePanel.x + SidePanel.w * i / AidCount, x1 = SidePanel.x + SidePanel.w * (i + 1) / AidCount;
            const SDL_Rect rect{x0, AidsTop(), x1 - x0, 74};
            const bool on = app.settings.trainAids[i];
            const SDL_Color ground = chip_ == i ? t.accent : t.raisedToo, word = tile(app, rect, ground);
            eye(app, {rect.x + rect.w / 2 - 23, rect.y + 8, 46, 34}, on, chip_ == i ? word : on ? t.accent : t.soft, ground);
            app.gfx.middle(names[i], rect.x + rect.w / 2, rect.y + 56, 16, word, Align::Center, Plain, rect.w - 8);
            app.zone(rect, AidZone + i);
        }
    }

    PlayerInfo info(Color color, bool over) const {
        PlayerInfo player;
        player.color = color;
        player.active = !over && record_.shown().sideToMove == color;
        if (!setup_.bot) {
            player.name = color == Color::White ? "Blancs" : "Noirs";
            player.detail = color == setup_.human ? "Joueur 1" : "Joueur 2";
        } else if (color == setup_.human) {
            player.name = "Vous";
        } else {
            player.name = profile_.name;
            player.detail = std::to_string(profile_.elo);
            player.bot = profile_.key;
        }
        player.clock = clockLabel(color);
        player.hurry = clock_.on() && clock_.remaining(color) < 20000;
        return player;
    }

    std::string statusText(bool ended) const {
        if (ended) return endText(status_);
        if (!record_.atEnd()) {
            return say("Coup {0} sur {1}, partie en pause", {std::to_string(record_.view()), std::to_string(record_.size())});
        }
        const bool white = record_.last().sideToMove == Color::White;
        std::string turn = white ? "Trait aux Blancs" : "Trait aux Noirs";
        if (setup_.bot) turn = record_.last().sideToMove == setup_.human ? "À vous de jouer" : say("{0} réfléchit...", {profile_.name});
        return status_.inCheck ? say("Échec ! {0}", {turn}) : turn;
    }

    void refresh(App& app) {
        if (setup_.autoRotate && !setup_.bot && record_.atEnd() && !board_.animating(app)) {
            board_.flipped = record_.last().sideToMove == Color::Black;
        }
        board_.show(app, record_);
        if (setup_.training) mark(app);
    }

    void play(App& app, const chess::Move& move) {
        const bool capture = chess::isCapture(record_.last(), move);
        const bool byBot = setup_.bot && record_.last().sideToMove != setup_.human;
        clock_.played(record_.last().sideToMove, record_.size() == 0);
        record_.play(move);
        status_ = record_.status();
        turnAt_ = app.now();
        keep(app);
        if (status_.result != chess::Result::Ongoing) {
            archive(app);
            soundEnd(app);
        } else if (setup_.bot && !setup_.training) {
            soundReaction(app, byBot);
        }
        if (setup_.bot && !setup_.training) react(app, byBot, capture);
    }

    void react(App& app, bool byBot, bool capture) {
        if (status_.result == chess::Result::Draw) {
            line_ = "Partie nulle. On remet ça ?";
        } else if (status_.result != chess::Result::Ongoing) {
            const bool humanWon = (status_.result == chess::Result::WhiteWins) == (setup_.human == Color::White);
            line_ = humanWon ? profile_.loses : profile_.wins;
            // Seule une victoire depuis un vrai départ et sans annulation compte.
            if (!humanWon || helped_ || !(setup_.chess960 || record_.keyAt(0) == chess::positionKey(chess::initialPosition()))) return;
            if (app.settings.beatenBots.insert(profile_.key).second) {
                News one{say("Nouveau bot battu : {0} !", {profile_.name}), tr("Nouveau bot battu"), shortName(profile_.name)};
                one.bot = profile_.key;
                app.announce(std::move(one));
                app.settings.save();
            }
        } else if (byBot && status_.inCheck) {
            line_ = profile_.check;
        } else if (byBot && capture) {
            line_ = profile_.capture;
        }
    }

    void botTurn(App& app) {
        if (app.now() - turnAt_ > 500) app.think();
        if (!bot_.thinking()) {
            // Son répertoire d'abord, puis le livre général pour les plus forts.
            if (app.now() - turnAt_ < (setup_.training ? 1500U : botPause(500))) return;
            const bool standard = record_.keyAt(0) == chess::positionKey(chess::initialPosition());
            if (standard) {
                if (const auto move = repertoireMove(profile_, record_.moves(), app.random)) return play(app, *move);
            }
            if (!setup_.chess960 && static_cast<int>(record_.size()) < profile_.bookPlies) {
                if (const auto move = app.openings.pick(record_.last(), app.random)) return play(app, *move);
            }
            bot_.start(record_, profile_, app.random(), botBudget());
            return;
        }
        // À l'entraînement, laisser le temps de préparer un coup.
        if (app.now() - turnAt_ < (setup_.training ? 1500U : botPause(800)) || !bot_.ready()) return;
        if (const auto move = bot_.poll()) play(app, *move);
    }

    void undo(App& app) {
        if (record_.size() == 0) return app.toast("Aucun coup à annuler");
        // Le bot a commencé et le joueur n'a encore rien joué.
        const bool botOpened = setup_.bot && record_.at(0).sideToMove != setup_.human;
        if (botOpened && record_.size() == 1) return app.toast("Aucun coup à annuler");
        bot_.cancel();
        bot_.poll();
        board_.clearPremoves();
        const auto back = [this] {
            record_.undo();
            clock_.undo();
        };
        back();
        if (setup_.bot && record_.last().sideToMove != setup_.human && record_.size() > 0) back();
        helped_ = true;
        spoken_ = 0;
        app.audio.skipWaiting();
        app.audio.play("annule", Quiet);
        status_ = record_.status();
        turnAt_ = app.now();
        keep(app);
        refresh(app);
    }

    void again(App& app) {
        GameSetup next = setup_;
        drawStart(app, next);
        // Couleur tirée au sort à chaque partie ; sinon on échange, sauf à l'entraînement.
        if (next.randomSide) next.human = app.random() % 2 == 0 ? Color::White : Color::Black;
        else if (!next.training) next.human = next.human == Color::White ? Color::Black : Color::White;
        app.replace(makeGameScreen(next));
    }

    void review(App& app) {
        ReviewSetup::Player white{"Blancs", "", ""}, black{"Noirs", "", ""};
        if (setup_.bot) {
            ReviewSetup::Player& human = setup_.human == Color::White ? white : black;
            ReviewSetup::Player& bot = setup_.human == Color::White ? black : white;
            human.name = "Vous";
            bot = {profile_.name, std::to_string(profile_.elo), profile_.key};
        }
        ReviewSetup review{record_, white, black, endText(status_), !setup_.autoRotate && setup_.human == Color::Black};
        review.game = archived_;
        if (setup_.bot) review.mine = setup_.human;
        review.opponent = setup_.bot ? profile_.name : "";
        review.date = todayText();
        app.push(makeReviewScreen(std::move(review)));
    }

    void leave(App& app, int player) {
        if (posterUp(app)) return app.home();
        if (record_.size() == 0) return app.pop();
        if (!canResign()) return app.leave("Quitter la partie ?");
        std::vector<std::string> options{"Continuer à jouer", "Page précédente", "Menu principal", "Abandonner la partie"};
        const bool nested = app.nested();
        if (!nested) options.erase(options.begin() + 1);
        app.ask("Quitter la partie ?", "Vous pourrez la reprendre plus tard.", options, [this, &app, player, nested](int choice) {
            if (!nested && choice > 0) ++choice;
            if (choice == 1 || choice == 2) keep(app);
            if (choice == 1) app.pop();
            if (choice == 2) app.home();
            if (choice == 3) askResign(app, player);
        }, true);
    }

    bool padsReady_ = true;
    GameSetup setup_;
    const BotProfile& profile_;
    GameRecord record_;
    GameClock clock_;
    chess::GameStatus status_;
    BoardView board_;
    MoveList moves_;
    LiveReview live_;
    Bot bot_;
    std::string attackedKey_;
    double chance_ = 50, target_ = 50;
    int chip_ = -1;
    bool judging_ = false;
    static constexpr double Blunder = 20;  // points de chances de gain, le seuil d'une gaffe au bilan
    std::unique_ptr<GameRecord> trial_;    // coup posé, en attente de l'avis du chat
    MoveCheck check_;
    std::optional<Refutation> warning_;
    bool insist_ = false;
    Uint32 pickedAt_ = 0;
    bool poster_ = true, told_ = false;
    std::vector<News> news_;  // sur l'affiche
    std::string line_;
    Uint32 turnAt_ = 0;
    int archived_ = 0;  // numéro dans l'historique
    int second_ = -1;             // dernière seconde entendue
    std::size_t spoken_ = 0;      // demi-coup de la dernière réaction du bot
    bool started_ = false, helped_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeGameScreen(const GameSetup& setup) { return std::make_unique<GameScreen>(setup); }

void resumeGame(App& app, SavedGame game) {
    if (game.setup.twoPads && !app.pairPads()) {
        game.setup.twoPads = false;  // on continue au tactile, ou avec une seule manette
        app.toast("Manette déconnectée : reconnectez-la, ou jouez au tactile");
    }
    app.push(std::make_unique<GameScreen>(game));
}

void resumeOr(App& app, const GameSetup& mode, std::function<void()> fresh) {
    const SavedGames::Slot slot = SavedGames::slotOf(mode);
    const auto& saved = app.saved.at(slot);
    if (!saved) return fresh();
    const std::string turn = std::to_string((saved->record.size() + 1) / 2);
    const std::string where = saved->setup.bot ? say("Contre {0}, au coup {1}.", {botByKey(saved->setup.opponent).name, turn}) : say("Vous en étiez au coup {0}.", {turn});
    app.ask("Reprendre la partie ?", where + " " + tr("Une nouvelle partie la remplacera."), {"Reprendre", "Nouvelle partie"},
            [&app, slot, fresh = std::move(fresh)](int choice) {
                if (choice == 1) {
                    app.saved.forget(slot);
                    return fresh();
                }
                resumeGame(app, *app.saved.at(slot));
            });
}
