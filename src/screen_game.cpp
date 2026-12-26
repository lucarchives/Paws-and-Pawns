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
        const bool over = status_.result != chess::Result::Ongoing;
        if (setup_.twoPads && !yours(app, input, over)) return leave(app, input.player);
        if (input.action == Action::Plus) return leave(app, input.player);
        if (input.action == Action::Back) {
            if (!board_.cancel()) leave(app, input.player);
            return;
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
        if (const auto move = board_.update(app, input, live && (humanTurn || board_.premover))) play(app, *move);
        else if (live && !humanTurn) botTurn(app);
        refresh(app);
        if (live && !humanTurn && !board_.premoves().empty() && record_.last().sideToMove == setup_.human) playPremove(app);
    }

    void draw(App& app) override {
        if (posterUp(app)) return drawPoster(app);
        board_.draw(app);
        const bool over = status_.result != chess::Result::Ongoing, ended = over && record_.atEnd();
        if (setup_.training) drawTraining(app, ended);
        else if (setup_.bot) drawAgainst(app, over, ended);
        else drawTogether(app, over, ended);
        drawKeys(app, over, ended);
    }

    const GameRecord* record() const override { return &record_; }
    bool twoPads() const override { return setup_.twoPads; }

private:
    static constexpr int ReviewZone = 500, AidZone = 600, BestZone = 620;
    static constexpr int Left = PanelLeft, Right = PanelRight;

    // --- Affichage
    void drawKeys(App& app, bool over, bool ended) {
        std::vector<Hint> commands;
        if (ended) commands = {{Action::Confirm, "Rejouer"}, {Action::X, "Bilan"}, {Action::Y, "Retourner"}, {Action::L, "Reculer"}, {Action::Back, "Quitter"}};
        else if (!record_.atEnd()) commands = {{Action::L, "Reculer"}, {Action::R, "Avancer"}, {Action::ZR, "Dernier coup"}, {Action::X, over ? "Bilan" : "Annuler"}, {Action::Back, "Quitter"}};
        else if (setup_.training) commands = {{Action::X, "Annuler"}, {Action::Minus, "Aides"}, {Action::Y, "Retourner"}, {Action::Back, "Quitter"}};
        else if (canResign()) commands = {{Action::X, "Annuler"}, {Action::Y, "Retourner"}, {Action::Minus, "Abandonner"}, {Action::Back, "Quitter"}};
        else commands = {{Action::Y, "Retourner"}, {Action::Back, "Quitter"}};
        keys(app, commands, ended);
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
        show(high, {SidePanel.x, 0, SidePanel.w, 236}, rgb(0x8f7cc4));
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
        return poster_ && !setup_.training && status_.result != chess::Result::Ongoing && record_.atEnd() && app.now() - turnAt_ > 1400 && !app.dialogOpen();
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
        end.ground = draw ? rgb(0x8f7cc4) : lost ? groundOf(app, profile_.key) : t.accent;
        end.cat = lost ? std::string("bot/") + profile_.key : draw ? "chat/las" : !setup_.bot && white ? "blanc/joi" : "chat/joi";
        end.left = draw ? tr("Partie nulle") : lost ? say("{0} gagne", {shortName(profile_.name)}) : setup_.bot ? tr("Vous gagnez") : tr(white ? "Les Blancs gagnent" : "Les Noirs gagnent");
        end.leftText = setup_.bot ? say("« {0} »", {tr(line_)}) : tr(endText(status_));
        end.right = plural((record_.size() + 1) / 2, "coup", "coups");
        end.rightText = subject(app);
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

    // Les deux camps ont fini : le bot réagit, puis la musique arrive avec l'affiche.
    void soundEnd(App& app) {
        const bool draw = status_.result == chess::Result::Draw;
        const bool lost = setup_.bot && !draw && (status_.result == chess::Result::WhiteWins) != (setup_.human == Color::White);
        app.audio.play(draw ? "nulle" : lost ? "defaite" : "victoire", 1, 1, 1350);
        if (setup_.bot && !setup_.training && !draw) app.audio.play(voiceOf(setup_.opponent) + (lost ? "-ricane" : "-decu"), 1, 1, 500);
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
        return record_.atEnd() && status_.result == chess::Result::Ongoing && (!setup_.bot || record_.last().sideToMove == setup_.human);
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
        const SDL_Rect scene{SidePanel.x, 0, SidePanel.w, 250};
        const auto index = judging_ ? judged() : std::nullopt;
        const ReviewedMove* move = index ? live_.move(*index) : nullptr;
        SDL_Color ground = ink::Pink;
        if (move != nullptr) {
            const QualityInfo& info = qualityInfo(move->quality);
            ground = {info.r, info.g, info.b, 255};
            verdict(app, scene, move->quality);
            const bool black = setup_.bot && setup_.human == Color::Black;
            corner(app, scene.x + 20, 38, scoreText(black ? -move->after : move->after), setup_.bot ? "pour vous" : "pour les Blancs", inkOn(app, ground), Align::Left, 138);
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
            corner(app, scene.x + scene.w - 20, 38, shortName(profile_.name), detail, inkOn(app, ground), Align::Right, 138);
        }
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
        app.gfx.middle(move->comment, Left, 311, 17, t.onDeep, Align::Left, Plain, Right - Left);
        if (!isError(move->quality) || !move->best) return 330;
        app.gfx.middle(say(humanToMove() ? "Meilleur : {0}. X pour l'annuler." : "Meilleur : {0}", {app.san(chess::toSan(record_.at(*index), *move->best))}),
                       Left, 335, 17, t.accent, Align::Left, Bold, Right - Left);
        return 354;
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
        const Theme& t = app.theme();
        int y = drawVerdict(app, ended);
        if (ended) {
            const SDL_Rect go{Left, y, Right - Left, 46};
            const SDL_Color word = tile(app, go, t.accent);
            app.gfx.middle("Bilan complet de la partie", go.x + 18, go.y + 23, 30, word, Align::Left, Title, go.w - 36);
            app.zone(go, ReviewZone);
            y += 54;
        } else if (aid(app, AidBest)) {
            drawBest(app, y);
            y += 54;
        }
        const auto [text, color] = situation(app, ended);
        const SDL_Rect strip{Left, y, Right - Left, 40};
        const SDL_Color ink = tile(app, strip, color);
        app.gfx.middle(text, strip.x + 14, strip.y + 20, 18, ink, Align::Left, Bold, strip.w - 28);
        y += 44;
        moves_.view = {Left - 12, y, Right - Left + 24, 554 - y};
        moves_.draw(app, record_);
        static const char* names[AidCount] = {"Bilan", "Coups", "Menaces", "Conseils", "Pré-coups"};
        for (int i = 0; i < AidCount; ++i) {
            const SDL_Rect rect{SidePanel.x + i * 112, 558, 112, 74};
            const bool on = app.settings.trainAids[i];
            const SDL_Color ground = chip_ == i ? t.accent : t.raisedToo, word = tile(app, rect, ground);
            eye(app, {rect.x + 33, rect.y + 8, 46, 34}, on, chip_ == i ? word : on ? t.accent : t.soft, ground);
            app.gfx.middle(names[i], rect.x + 56, rect.y + 56, 16, word, Align::Center, Plain, 104);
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
        if (status_.result == chess::Result::Draw) app.toast(endText(status_));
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
                app.toast(say("Nouveau bot battu : {0} !", {profile_.name}));
                app.settings.save();
            }
        } else if (byBot && status_.inCheck) {
            line_ = profile_.check;
        } else if (byBot && capture) {
            line_ = profile_.capture;
        }
    }

    void botTurn(App& app) {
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
        app.audio.play("annule");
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
        if (!canResign()) return app.pop();
        app.ask("Quitter la partie ?", "Vous pourrez la reprendre plus tard.",
                {"Continuer à jouer", "Quitter", "Abandonner la partie"}, [this, &app, player](int choice) {
                    if (choice == 1) {
                        keep(app);
                        app.pop();
                    }
                    if (choice == 2) askResign(app, player);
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
    bool poster_ = true;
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
