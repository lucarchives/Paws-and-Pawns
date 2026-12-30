// Parties jouées, et erreurs à revoir.
#include "board_view.hpp"
#include "bots.hpp"
#include "puzzles.hpp"
#include "review.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>

namespace {

using chess::Color;

std::string dayText(const std::string& date) {  // AAAA-MM-JJ
    return date.size() == 10 ? date.substr(8, 2) + "/" + date.substr(5, 2) + "/" + date.substr(0, 4) : date;
}

std::string dueText(const Card& card) {
    const int days = card.due - today();
    if (days <= 0) return tr("Aujourd'hui");
    return days == 1 ? tr("Demain") : say("Dans {0}", {plural(static_cast<std::size_t>(days), "jour", "jours")});
}

PgnPlayers playersOf(const FinishedGame& game) {
    PgnPlayers players{tr("Blancs"), tr("Noirs")};
    if (!game.sided) return players;
    const bool white = game.human == Color::White;
    std::string& other = white ? players.black : players.white;
    (white ? players.white : players.black) = tr("Vous");
    other = opponentName(game);
    if (game.kind != FinishedGame::Lichess) {
        // Un bot qui imite un grand joueur n'est pas ce joueur : le fichier le dit.
        other += " (bot Paws and Pawns)";
        (white ? players.blackElo : players.whiteElo) = botByKey(game.opponent).elo;
    }
    return players;
}

class HistoryScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        const int touched = input.tapped ? app.hit(input.x, input.y) : -1;
        if (input.action == Action::L) return show((tab_ + Tabs - 1) % Tabs);
        if (input.action == Action::R) return show((tab_ + 1) % Tabs);
        if (touched >= TabId && touched < TabId + Tabs) return show(touched - TabId);
        refresh(app);
        if (input.action == Action::X && !app.history.games().empty()) return exportAll(app);
        const int chosen = list_.update(app, input, static_cast<int>(shown_.size()));
        if (chosen >= 0) choose(app, shown_[static_cast<std::size_t>(chosen)]);
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        refresh(app);
        title(app, "Mes parties", 26, 400);
        tabs(app, {"Toutes", "Contre un bot", "À deux", "Entraînement", "Lichess"}, tab_, {450, 28, 804, 48}, 38, TabId, Align::Right);
        const int count = static_cast<int>(shown_.size());
        const int foot = ScreenHeight - (app.history.games().empty() ? 0 : SafeBottom + 76);
        list_.view = tall() ? SDL_Rect{16, Content.y, 528, foot - Content.y} : SDL_Rect{26, 100, 1228, 556};
        list_.itemHeight = tall() ? 100 : 94;
        if (shown_.empty() && tall()) {
            const SDL_Rect box{16, Content.y, 528, 420};
            const SDL_Color ink = tile(app, box, t.card);
            app.gfx.paragraph(app.history.games().empty() ? "Vos parties terminées apparaîtront ici." : "Aucune partie de ce type pour l'instant.", box.x + 24, box.y + 24, 480, 42, ink, 130, Align::Left, Title);
            plainCat(app, "chat/dor", {box.x + 130, box.y + 150, 268, 270}, t.card);
        } else if (shown_.empty()) {
            const SDL_Rect box{26, 100, 1228, 480};
            const bool none = app.history.games().empty();
            const SDL_Color ink = tile(app, box, t.card);
            plainCat(app, "chat/dor", {box.x + 60, box.y + 60, 360, 420}, t.card);
            app.gfx.paragraph(none ? "Vos parties terminées apparaîtront ici." : "Aucune partie de ce type pour l'instant.", box.x + 470, box.y + 160, 690, 60, ink, 200, Align::Left, Title);
        }
        app.gfx.clip(&list_.view);
        for (int i = 0; i < count; ++i) {
            if (!list_.visible(i)) continue;
            if (const FinishedGame* game = app.history.find(shown_[static_cast<std::size_t>(i)])) row(app, list_, i, *game);
        }
        app.gfx.clip(nullptr);
        list_.drawBar(app, count);
        std::vector<Hint> commands;
        if (!shown_.empty()) commands.push_back({Action::Confirm, "Ouvrir"});
        commands.push_back({Action::L, "Onglet"});
        if (!app.history.games().empty()) commands.push_back({Action::X, "Tout exporter"});
        commands.push_back({Action::Back, "Retour"});
        footer(app, commands);
    }

private:
    static constexpr int Tabs = 5, TabId = 5000;

    void show(int tab) {
        tab_ = tab;
        list_.reset();
        count_ = static_cast<std::size_t>(-1);
    }

    void refresh(const App& app) {
        if (count_ == app.history.games().size()) return;
        count_ = app.history.games().size();
        shown_.clear();
        for (auto game = app.history.games().rbegin(); game != app.history.games().rend(); ++game) {
            if (tab_ == 0 || game->kind == static_cast<FinishedGame::Kind>(tab_ - 1)) shown_.push_back(game->id);
        }
        if (list_.focus >= static_cast<int>(shown_.size())) list_.reset();
    }

    static void row(App& app, const ScrollList& list, int index, const FinishedGame& game) {
        const SDL_Rect rect = list.item(index), view = list.view;
        if (tall()) return tallRow(app, rect, game);
        const SDL_Color ink = choice(app, rect, index == list.focus);
        const int middle = rect.y + rect.h / 2, high = rect.y + 31, low = rect.y + 62;
        // Le portrait, coupé aussi par le bord de la liste.
        const SDL_Rect face{rect.x, rect.y, 100, rect.h};
        if (!game.opponent.empty() && game.kind != FinishedGame::Lichess) avatar(app, game.opponent, face, groundOf(app, game.opponent));
        else plainCat(app, game.kind == FinishedGame::Lichess ? "chat/cote" : game.kind == FinishedGame::Training ? "chat/lun" : "chat/vus", face, app.theme().stage);
        app.gfx.clip(&view);
        std::string name = opponentName(game);
        if (name.empty()) name = tr(game.kind == FinishedGame::Training ? "Entraînement" : "À deux");
        app.gfx.middle(name, rect.x + 116, high, 38, ink, Align::Left, Title, 290);
        std::string kind = game.kind == FinishedGame::Training && !game.opponent.empty() ? tr("Entraînement") : "";
        const auto add = [&](const std::string& text) { kind += (kind.empty() ? "" : ", ") + text; };
        if (!game.opponent.empty() && game.kind == FinishedGame::Bot) add(std::to_string(botByKey(game.opponent).elo));
        if (game.chess960) add("Chess960");
        if (game.seconds > 0) add(say(game.increment > 0 ? "{0} min + {1} s" : "{0} min", {std::to_string(game.seconds / 60), std::to_string(game.increment)}));
        add(plural(static_cast<std::size_t>((game.plies() + 1) / 2), "coup", "coups"));
        app.gfx.middle(kind, rect.x + 116, low, 17, ink, Align::Left, Plain, 290);
        if (!game.opening.empty()) {
            const std::string opening = openingName(game.opening);
            app.gfx.paragraph(opening, rect.x + 422, middle - std::min(48, app.gfx.paragraphHeight(opening, 318, 18)) / 2, 318, 18, ink, 48);
        }
        const bool draw = game.result == chess::Result::Draw, whiteWins = game.result == chess::Result::WhiteWins;
        const int outcome = draw ? 0 : !game.sided ? 0 : game.points() == 2 ? 1 : -1;
        if (draw || game.sided) {
            result(app, {rect.x + 760, middle - 19, 62, 38}, outcome);
        } else {
            app.gfx.circle(rect.x + 791, middle, 15, ink);
            if (whiteWins) app.gfx.circle(rect.x + 791, middle, 12, ink::Cream);
        }
        app.gfx.middle(draw ? "Nulle" : !game.sided ? (whiteWins ? "Blancs" : "Noirs") : outcome > 0 ? "Gagnée" : "Perdue", rect.x + 836, middle, 19, ink, Align::Left, Bold, 120);
        std::string precision = "−";
        if (game.sided && game.mine() >= 0) precision = percent(static_cast<int>(std::lround(game.mine())));
        else if (!game.sided && game.reviewed()) precision = std::to_string(std::lround(game.accuracy[0])) + " / " + std::to_string(std::lround(game.accuracy[1]));
        app.gfx.middle(precision, rect.x + 1026, middle, 38, ink, Align::Center, Title, 120);
        app.gfx.middle(dayText(game.date), rect.x + rect.w - 20, middle, 18, ink, Align::Right, Plain, 120);
    }

    // Sur un téléphone : le portrait, l'adversaire et l'ouverture, puis le résultat et la précision.
    static void tallRow(App& app, const SDL_Rect& rect, const FinishedGame& game) {
        const SDL_Color ink = tile(app, rect, app.theme().card);
        const SDL_Rect face{rect.x, rect.y, 92, rect.h};
        if (!game.opponent.empty() && game.kind != FinishedGame::Lichess) avatar(app, game.opponent, face, groundOf(app, game.opponent));
        else plainCat(app, game.kind == FinishedGame::Lichess ? "chat/cote" : game.kind == FinishedGame::Training ? "chat/lun" : "chat/vus", face, app.theme().stage);
        std::string name = opponentName(game);
        if (name.empty()) name = tr(game.kind == FinishedGame::Training ? "Entraînement" : "À deux");
        const int left = rect.x + 108, right = rect.x + rect.w - 16;
        const bool draw = game.result == chess::Result::Draw, whiteWins = game.result == chess::Result::WhiteWins;
        const int outcome = draw || !game.sided ? 0 : game.points() == 2 ? 1 : -1;
        const char* const how = draw ? "Nulle" : !game.sided ? (whiteWins ? "Blancs" : "Noirs") : outcome > 0 ? "Gagnée" : "Perdue";
        std::string precision;
        if (game.sided && game.mine() >= 0) precision = percent(static_cast<int>(std::lround(game.mine())));
        else if (!game.sided && game.reviewed()) precision = std::to_string(std::lround(game.accuracy[0])) + " / " + std::to_string(std::lround(game.accuracy[1]));
        result(app, {right - 48, rect.y + 13, 48, 30}, outcome);
        const int word = app.gfx.middle(how, right - 56, rect.y + 28, 18, ink, Align::Right, Bold, 110);
        app.gfx.middle(name, left, rect.y + 27, 33, ink, Align::Left, Title, right - 72 - word - left);
        if (!game.opening.empty()) app.gfx.middle(openingName(game.opening), left, rect.y + 54, 17, ink, Align::Left, Plain, right - left - 90);
        app.gfx.middle(dayText(game.date) + ", " + plural(static_cast<std::size_t>((game.plies() + 1) / 2), "coup", "coups"), left, rect.y + (game.opening.empty() ? 62 : 76), 17, ink, Align::Left, Plain, 260);
        app.gfx.middle(precision, right, rect.y + 68, 32, ink, Align::Right, Title, 110);
    }

    void choose(App& app, int id) {
        const FinishedGame* game = app.history.find(id);
        if (game == nullptr) return;
        const std::string name = opponentName(*game);
        app.ask(name.empty() ? tr("Partie") : say("Contre {0}", {name}), endText(statusOf(*game)) + ", " + dayText(game->date),
                {"Bilan complet", "Exporter en PGN", "Supprimer"}, [this, &app, id](int choice) {
                    const FinishedGame* chosen = app.history.find(id);
                    if (chosen == nullptr) return;
                    try {
                        if (choice == 0) return app.push(makeReviewScreen(reviewOf(*chosen)));
                        if (choice == 1) return report(app, app.history.writePgn("pawsandpawns-" + chosen->date + "-" + std::to_string(id) + ".pgn", toPgn(*chosen, playersOf(*chosen))));
                    } catch (const std::exception&) {
                        return app.toast("Partie illisible");
                    }
                    app.ask("Supprimer cette partie ?", "Elle disparaîtra aussi de vos statistiques.", {"Garder", "Supprimer"}, [this, &app, id](int sure) {
                        if (sure == 1) app.history.remove(id);
                        count_ = static_cast<std::size_t>(-1);
                    }, true);
                }, true);
    }

    static void exportAll(App& app) {
        std::string all;
        for (const FinishedGame& game : app.history.games()) {
            try {
                all += toPgn(game, playersOf(game));
            } catch (const std::exception&) {
                // Une ligne abîmée n'empêche pas d'exporter les autres.
            }
        }
        report(app, app.history.writePgn("pawsandpawns-toutes-les-parties.pgn", all));
    }

    static void report(App& app, const std::string& file) {
        app.toast(file.empty() ? tr("Écriture impossible sur la carte SD") : say("Enregistré : {0}", {(Web ? "" : "switch/PawsAndPawns/") + file}));
    }

    ScrollList list_;
    std::vector<int> shown_;
    std::size_t count_ = static_cast<std::size_t>(-1);
    int tab_ = 0;
};

// Une erreur à la fois : retrouver mieux que le coup joué dans la partie.
class MistakeScreen : public Screen {
public:
    explicit MistakeScreen(std::vector<std::string> positions) : positions_(std::move(positions)) {}
    ~MistakeScreen() override { cancelCheck(); }

    const GameRecord* record() const override { return &record_; }

    void update(App& app, const Input& input) override {
        if (!started_) {
            started_ = true;
            if (!open(app)) return;
        }
        if (input.action == Action::Back) {
            if (input.direct || !board_.cancel()) app.leave("Quitter l'exercice ?");
            return;
        }
        if (thread_.joinable()) {
            if (checked_) judged(app);
        } else if (solved_) {
            const bool go = input.action == Action::Confirm || (input.tapped && app.hit(input.x, input.y) == NextZone);
            if (go) return next(app);
        } else {
            if (board_.wrong >= 0 && app.now() - wrongAt_ > 900) board_.wrong = -1;
            if (input.action == Action::X) {
                missed_ = true;
                if (board_.hint != best_.from) app.audio.play("indice");
                board_.hint = best_.from;
            } else if (input.action == Action::Y) {
                missed_ = revealed_ = true;
                solve(app, best_);
            } else if (const auto move = board_.update(app, input, true)) {
                if (*move == best_) solve(app, best_);
                else if (*move == played_) refuse(app, *move);
                else check(*move);
            }
        }
        board_.show(app, record_);
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        if (!mistake_) return;
        board_.draw(app, !solved_);
        const bool checking = thread_.joinable(), refused = !solved_ && !checking && (board_.wrong >= 0 || refused_);
        const SDL_Rect scene = sceneOf(264);
        if (checking) stage(app, scene, app.theme().stage, "court/bas", upper(tr("Hum...")), Jaw::Flat);
        else if (solved_) stage(app, scene, missed_ ? app.theme().dark : t.accent, missed_ ? "court/lun" : "court/joi", upper(tr(revealed_ ? "Voilà" : "Bravo !")), missed_ ? Jaw::Flat : Jaw::Grin);
        else if (refused) stage(app, scene, ink::Red, "court/eff", upper(tr("Non !")), Jaw::Pout);
        else stage(app, scene, app.theme().stage, "court/dou", upper(tr("Cherchez")));

        below(app, 264);
        const SDL_Color ink = panel(app, 264);
        const bool packed = tight(264) && solved_;
        const int up = tall() ? 12 : 0;
        medal(app, mistake_->quality, {PanelLeft, 284 - up, 50, 50});
        app.gfx.middle(say("Vous aviez joué {0}", {app.san(chess::toSan(start_, played_))}), PanelLeft + 66, 298 - up, 34, ink, Align::Left, Title, PanelWidth - 66);
        const std::string where = mistake_->opponent.empty() ? dayText(mistake_->date) : say("Contre {0}", {mistake_->opponent}) + ", " + dayText(mistake_->date);
        app.gfx.middle(where, PanelLeft + 66, 326 - up, 17, t.soft, Align::Left, Plain, PanelWidth - 66);
        const bool white = start_.sideToMove == Color::White;
        const int row = 362 - (tall() ? 18 : 0);
        if (!packed) app.gfx.circle(PanelLeft + 10, row, 10, ink::Cream);
        if (!white && !packed) app.gfx.circle(PanelLeft + 10, row, 8, ink::Night);
        if (!packed) app.gfx.middle(white ? "Vous avez les Blancs" : "Vous avez les Noirs", PanelLeft + 30, row, 18, ink, Align::Left, Plain, 240);
        if (!packed) app.gfx.middle(say("Erreur {0} sur {1}", {std::to_string(index_ + 1), std::to_string(positions_.size())}), PanelRight, row, 18, t.accent, Align::Right, Bold, 210);

        std::string title, text;
        if (checking) {
            title = "Je vérifie votre coup...";
            text = "Stockfish compare avec le meilleur.";
        } else if (solved_) {
            title = revealed_ ? "Voici la solution" : other_ ? "Très bien, ce coup est aussi bon !" : missed_ ? "Trouvé, avec un coup de pouce" : "Oui, c'était le meilleur coup !";
            text = mistake_->learned() ? tr("Erreur comprise : elle ne reviendra plus.") : say("Prochaine révision : {0}", {dueText(mistake_->card)});
        } else if (refused) {
            title = "Ce n'est pas assez bon";
            text = "Réessayez, ou X pour un indice";
        } else {
            title = "Trouvez mieux";
            text = board_.hint >= 0 ? "Jouez la pièce en vert, ou Y pour voir le coup" : "Tout coup presque aussi fort que le meilleur est accepté.";
        }
        const int strips = packed ? 328 : tall() ? 364 : 390;
        strip(app, strips, title, text, solved_ && !missed_ ? Good : refused ? ink::Red : t.raised);
        const std::string more = solved_ && other_ ? say("Meilleur : {0}", {app.san(chess::toSan(start_, best_))}) : mistake_->seen > 1 ? say("Commise {0} fois", {std::to_string(mistake_->seen)}) : std::string();
        if (!tall() || KeysTop - strips > 176 || !solved_) app.gfx.middle(more, PanelLeft, strips + (tall() ? 94 : 104), 19, t.soft, Align::Left, Plain, PanelWidth);
        if (solved_) goButton(app, tall() ? KeysTop - 68 : 556, index_ + 1 < positions_.size() ? "Erreur suivante" : "Terminer", NextZone);
        std::vector<Hint> commands;
        if (solved_) commands = {{Action::Confirm, index_ + 1 < positions_.size() ? "Suivant" : "Terminer"}};
        else commands = {{Action::X, "Indice"}, {Action::Y, "Solution"}};
        commands.push_back({Action::Back, "Quitter"});
        keys(app, commands, solved_);
    }

private:
    static constexpr int NextZone = 700;

    bool open(App& app) {
        while (index_ < positions_.size() && app.revisions.find(positions_[index_]) == nullptr) ++index_;
        if (index_ >= positions_.size()) {
            app.pop();
            return false;
        }
        mistake_ = *app.revisions.find(positions_[index_]);
        start_ = chess::positionFromFen(mistake_->position);
        best_ = *chess::parseUci(mistake_->best);
        played_ = *chess::parseUci(mistake_->played);
        record_ = GameRecord(start_);
        board_.reset();
        board_.badge.clear();
        board_.hint = board_.wrong = -1;
        board_.flipped = start_.sideToMove == Color::Black;
        board_.cursor = board_.flipped ? 52 : 12;
        solved_ = missed_ = revealed_ = other_ = refused_ = false;
        return true;
    }

    void next(App& app) {
        ++index_;
        if (index_ < positions_.size()) {
            open(app);
            return;
        }
        app.announce({say("Révision terminée : {0} sur {1} du premier coup", {std::to_string(found_), std::to_string(positions_.size())})});
        if (onDone) app.completed();
        else app.pop();
    }

    void solve(App& app, const chess::Move& move) {
        record_.play(move);
        solved_ = true;
        refused_ = false;
        board_.hint = board_.wrong = -1;
        board_.badge = other_ ? "excellent" : "meilleur";
        found_ += !missed_;
        app.revisions.answer(mistake_->position, !missed_, today());
        if (const Mistake* updated = app.revisions.find(mistake_->position)) mistake_ = *updated;
        app.audio.play(revealed_ ? "indice" : "juste", 1, 1, 260);
    }

    void refuse(App& app, const chess::Move& move) {
        missed_ = refused_ = true;
        wrongAt_ = app.now();
        board_.reject(app, move);
        app.audio.play("faux"), app.feel(App::Mood::Sorry);
    }

    // Un autre coup peut valoir le meilleur : Stockfish tranche, sans figer l'écran.
    void check(const chess::Move& move) {
        tried_ = move;
        stop_ = checked_ = false;
        GameRecord after(start_);
        after.play(move);
        thread_ = std::thread([this, after] {
            const Evaluation evaluation = evaluate(after, 1, 120000, 3000, 1, &stop_);
            score_ = after.at(0).sideToMove == Color::White ? evaluation.score : -evaluation.score;
            checked_ = true;
        });
    }

    void judged(App& app) {
        thread_.join();
        // Cinq points de chances de gain : moins qu'une imprécision.
        if (winChance(mistake_->before) - winChance(score_) <= 5) {
            other_ = true;
            solve(app, tried_);
        } else {
            refuse(app, tried_);
        }
    }

    void cancelCheck() {
        stop_ = true;
        if (thread_.joinable()) thread_.join();
    }

    std::vector<std::string> positions_;
    std::size_t index_ = 0;
    std::optional<Mistake> mistake_;
    chess::Position start_ = chess::initialPosition();
    chess::Move best_, played_, tried_;
    GameRecord record_;
    BoardView board_;
    std::thread thread_;
    std::atomic<bool> stop_{false}, checked_{false};
    int score_ = 0, found_ = 0;
    bool started_ = false, solved_ = false, missed_ = false, revealed_ = false, other_ = false, refused_ = false;
    Uint32 wrongAt_ = 0;
};

class MistakesScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        analyse(app);
        const int touched = input.tapped ? app.hit(input.x, input.y) : -1;
        if (input.action == Action::L || input.action == Action::R) return open(app, 1 - tab_);
        if (touched == TabId || touched == TabId + 1) return open(app, touched - TabId);
        if (tab_ == 1) return updatePuzzles(app, input, touched == StartId);
        const auto& all = app.revisions.mistakes();
        if (input.action == Action::Plus || touched == StartId) {
            const std::vector<std::string> due = app.revisions.dueMistakes(today());
            if (due.empty()) return app.toast("Rien à revoir aujourd'hui");
            return practise(app, due);
        }
        const int chosen = list_.update(app, input, static_cast<int>(all.size()));
        if (chosen < 0) {
            if (input.action == Action::X && list_.focus < static_cast<int>(all.size())) {
                const std::string position = at(app, list_.focus).position;
                app.ask("Oublier cette erreur ?", "Elle ne reviendra plus dans vos révisions.", {"Garder", "Oublier"}, [this, &app, position](int choice) {
                    if (choice != 1) return;
                    app.revisions.forget(position);
                    list_.reset();
                }, true);
            }
            return;
        }
        practise(app, {at(app, chosen).position});
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const auto& all = app.revisions.mistakes();
        const std::size_t total = app.revisions.due(today()), due = tab_ == 1 ? app.revisions.duePuzzles(today()).size() : app.revisions.dueMistakes(today()).size();
        if (tall()) title(app, "Mes erreurs"), backButton(app);
        column(app, total > 0 ? "chat/dou" : "chat/joi", {std::to_string(total), total > 0 ? Jaw::Pout : Jaw::Grin}, "À revoir", "Vos erreurs reviennent, jusqu'à être comprises.");
        if (!tall()) title(app, "Mes erreurs", Content.x, 400);
        tabs(app, {tr("Parties"), tr("Problèmes")}, tab_, {854, 24, 400, 46}, 32, TabId, Align::Right);
        if (tab_ == 1) return drawPuzzles(app, due);

        list_.view = listPlace();
        list_.itemHeight = tall() ? 112 : 141;
        if (all.empty()) {
            const SDL_Rect box = listPlace();
            const SDL_Color ink = tile(app, box, t.card);
            const int used = app.gfx.paragraph("Aucune erreur enregistrée pour l'instant", box.x + 28, box.y + 30, box.w - 56, 54, ink, 120, Align::Left, Title);
            app.gfx.paragraph("Vos propres erreurs deviennent des problèmes, qui reviennent quelques jours plus tard.", box.x + 28, box.y + 46 + used, box.w - 56, 20, ink, 80);
            if (tall() && box.h > 430) plainCat(app, "chat/dor", {box.x + 130, box.y + box.h - 250, 268, 250}, t.card);
        }
        app.gfx.clip(&list_.view);
        for (int i = 0; i < static_cast<int>(all.size()); ++i) {
            if (!list_.visible(i)) continue;
            const Mistake& mistake = at(app, i);
            const SDL_Rect rect = list_.item(i);
            const SDL_Color ink = choice(app, rect, i == list_.focus);
            medal(app, mistake.quality, {rect.x + 28, rect.y + rect.h / 2 - 28, 56, 56});
            const chess::Position position = chess::positionFromFen(mistake.position);
            const std::string number = std::to_string(position.fullmoveNumber) + (position.sideToMove == Color::White ? ". " : "... ");
            app.gfx.middle(number + app.san(chess::toSan(position, *chess::parseUci(mistake.played))), rect.x + 100, rect.y + (tall() ? 34 : 50), tall() ? 40 : 54, ink, Align::Left, Title, rect.w - 390 + (tall() ? 110 : 0));
            app.gfx.middle(mistake.opponent.empty() ? dayText(mistake.date) : say("Contre {0}", {mistake.opponent}) + ", " + dayText(mistake.date),
                           rect.x + 100, rect.y + (tall() ? 74 : 96), tall() ? 17 : 19, ink, Align::Left, Plain, rect.w - 390 + (tall() ? 130 : 0));
            drawCard(app, rect, mistake.card, mistake.learned(), i == list_.focus, ink);
        }
        app.gfx.clip(nullptr);
        list_.drawBar(app, static_cast<int>(all.size()));

        const SDL_Rect left = counter(0), right = counter(1);
        const SDL_Color ink = tile(app, left, t.deep);
        tile(app, right, t.deep);
        const int learned = app.revisions.learned();
        app.gfx.middle(std::to_string(learned), left.x + 28, left.y + (tall() ? 36 : 46), tall() ? 46 : 56, t.accent);
        app.gfx.middle(agreed(static_cast<std::size_t>(learned), "erreur comprise", "erreurs comprises"), left.x + 28, left.y + (tall() ? 74 : 92), 19, ink, Align::Left, Plain, left.w - 40);
        const std::size_t waiting = pending(app).size();
        if (waiting == 0) {
            const auto read = std::count_if(app.history.games().begin(), app.history.games().end(), [](const FinishedGame& game) { return game.reviewed(); });
            app.gfx.middle(std::to_string(read), right.x + 28, right.y + (tall() ? 36 : 46), tall() ? 46 : 56, t.accent);
            app.gfx.middle(agreed(static_cast<std::size_t>(read), "partie analysée", "parties analysées"), right.x + 28, right.y + (tall() ? 74 : 92), 19, ink, Align::Left, Plain, right.w - 40);
        } else {
            app.gfx.middle(say("{0} à analyser", {plural(waiting, "partie", "parties")}), right.x + 28, right.y + (tall() ? 24 : 34), 30, t.accent, Align::Left, Title, right.w - 44);
            app.gfx.middle(name_, right.x + 28, right.y + (tall() ? 50 : 66), 17, ink, Align::Left, Plain, right.w - 44);
            app.gfx.fill({right.x + 28, right.y + right.h - 30, right.w - 56, 12}, t.raised);
            app.gfx.fill({right.x + 28, right.y + right.h - 30, static_cast<int>(std::lround((right.w - 56) * steady_.shown())), 12}, t.accent);
        }
        drawStart(app, due, !all.empty());
    }

private:
    static constexpr int StartId = 5000, TabId = 5001;

    // À la verticale : la liste, les deux compteurs, puis le bouton du bas.
    static SDL_Rect listPlace() { return tall() ? SDL_Rect{16, Content.y, 528, bottomButtonTop() - 116 - Content.y} : SDL_Rect{424, 108, 830, 274}; }
    static SDL_Rect counter(int i) { return tall() ? SDL_Rect{16 + i * 267, bottomButtonTop() - 108, 261, 100} : SDL_Rect{424 + i * 420, 392, 410, 120}; }

    void drawStart(App& app, std::size_t due, bool any) {
        const Theme& t = app.theme();
        if (tall()) return bottomButton(app, due > 0 ? "Commencer" : "Rien à revoir aujourd'hui", StartId, due > 0);
        const SDL_Rect go{424, 522, 830, 134};
        const SDL_Color verb = tile(app, go, due > 0 ? t.accent : t.raisedToo);
        app.gfx.middle(due > 0 ? "Commencer" : "Rien à revoir aujourd'hui", go.x + 32, go.y + 67, due > 0 ? 76 : 50, verb, Align::Left, Title, 680);
        if (due > 0) key(app, "+", go.x + go.w - 62, go.y + 67, 28, t.deep, t.onDeep);
        app.zone(go, StartId);
        std::vector<Hint> commands{{Action::Plus, "Commencer"}, {Action::L, "Onglet"}};
        if (any) commands.insert(commands.end(), {{Action::Confirm, "Revoir"}, {Action::X, "Oublier"}});
        commands.push_back({Action::Back, "Retour"});
        footer(app, commands, Content.x);
    }

    void open(App& app, int tab) {
        if (tab == tab_) return;
        tab_ = tab;
        list_.reset();
        app.audio.play("cran");
    }

    // --- Problèmes ratés
    struct Row {
        Puzzle puzzle;
        std::string theme;
    };

    // Relus dans la base quand la liste change, le plus récent en haut.
    const std::vector<Row>& rows(const App& app) {
        std::string stamp;
        for (const FailedPuzzle& failed : app.revisions.puzzles()) stamp += failed.id + ',';
        if (stamp == stamp_) return rows_;
        stamp_ = stamp;
        rows_.clear();
        for (auto failed = app.revisions.puzzles().rbegin(); failed != app.revisions.puzzles().rend(); ++failed) {
            Row row;
            if (!app.puzzles.find(failed->id, row.puzzle)) continue;
            for (const PuzzleTheme& theme : puzzleThemes()) if (row.theme.empty() && theme.key[0] != 0 && row.puzzle.hasTheme(theme.key)) row.theme = theme.name;
            if (row.theme.empty()) row.theme = "Problème";
            rows_.push_back(std::move(row));
        }
        return rows_;
    }

    static const FailedPuzzle& failure(const App& app, const std::string& id) {
        return *std::find_if(app.revisions.puzzles().begin(), app.revisions.puzzles().end(), [&](const FailedPuzzle& one) { return one.id == id; });
    }

    void updatePuzzles(App& app, const Input& input, bool start) {
        const std::vector<Row>& all = rows(app);
        if (input.action == Action::Plus || start) {
            std::vector<Puzzle> queue;
            for (const std::string& id : app.revisions.duePuzzles(today())) {
                for (const Row& row : all) if (row.puzzle.id == id) queue.push_back(row.puzzle);
            }
            if (queue.empty()) return app.toast("Rien à revoir aujourd'hui");
            return app.push(makePuzzlesScreen(std::move(queue)));
        }
        const int chosen = list_.update(app, input, static_cast<int>(all.size()));
        if (chosen >= 0) return app.push(makePuzzlesScreen({all[static_cast<std::size_t>(chosen)].puzzle}));
        if (input.action != Action::X || list_.focus >= static_cast<int>(all.size())) return;
        app.ask("Oublier ce problème ?", "Il ne reviendra plus dans vos révisions.", {"Garder", "Oublier"}, [this, &app, id = all[static_cast<std::size_t>(list_.focus)].puzzle.id](int choice) {
            if (choice != 1) return;
            app.revisions.forgetPuzzle(id);
            list_.reset();
        }, true);
    }

    void drawPuzzles(App& app, std::size_t due) {
        const Theme& t = app.theme();
        const std::vector<Row>& all = rows(app);
        list_.view = listPlace();
        list_.itemHeight = tall() ? 112 : 141;
        if (all.empty()) {
            const SDL_Rect box = listPlace();
            const SDL_Color ink = tile(app, box, t.card);
            const int used = app.gfx.paragraph("Aucun problème raté pour l'instant", box.x + 28, box.y + 30, box.w - 56, 54, ink, 120, Align::Left, Title);
            app.gfx.paragraph("Un problème raté revient le lendemain, puis de plus en plus tard, jusqu'à être compris.", box.x + 28, box.y + 46 + used, box.w - 56, 20, ink, 80);
        }
        app.gfx.clip(&list_.view);
        for (int i = 0; i < static_cast<int>(all.size()); ++i) {
            if (!list_.visible(i)) continue;
            const Row& row = all[static_cast<std::size_t>(i)];
            const FailedPuzzle& failed = failure(app, row.puzzle.id);
            const SDL_Rect rect = list_.item(i);
            const SDL_Color ink = choice(app, rect, i == list_.focus);
            result(app, {rect.x + 28, rect.y + rect.h / 2 - 24, 56, 48}, failed.learned() ? 1 : -1);
            app.gfx.middle(row.theme, rect.x + 100, rect.y + (tall() ? 34 : 50), tall() ? 36 : 46, ink, Align::Left, Title, rect.w - 360 + (tall() ? 110 : 0));
            app.gfx.middle(say("Difficulté {0}", {std::to_string(row.puzzle.rating)}) + ", " + say(failed.seen > 1 ? "raté {1} fois, dernière le {0}" : "raté le {0}", {dayText(failed.date), std::to_string(failed.seen)}),
                           rect.x + 100, rect.y + (tall() ? 74 : 96), tall() ? 17 : 19, ink, Align::Left, Plain, rect.w - 360 + (tall() ? 110 : 0));
            drawCard(app, rect, failed.card, failed.learned(), i == list_.focus, ink);
        }
        app.gfx.clip(nullptr);
        list_.drawBar(app, static_cast<int>(all.size()));

        const SDL_Rect left = counter(0), right = counter(1);
        const SDL_Color ink = tile(app, left, t.deep);
        tile(app, right, t.deep);
        const auto learned = std::count_if(app.revisions.puzzles().begin(), app.revisions.puzzles().end(), [](const FailedPuzzle& one) { return one.learned(); });
        const auto kept = static_cast<long>(app.revisions.puzzles().size()) - learned;
        app.gfx.middle(std::to_string(learned), left.x + 28, left.y + (tall() ? 36 : 46), tall() ? 46 : 56, t.accent);
        app.gfx.middle(agreed(static_cast<std::size_t>(learned), "problème compris", "problèmes compris"), left.x + 28, left.y + (tall() ? 74 : 92), 19, ink, Align::Left, Plain, left.w - 40);
        app.gfx.middle(std::to_string(kept), right.x + 28, right.y + (tall() ? 36 : 46), tall() ? 46 : 56, t.accent);
        app.gfx.middle(agreed(static_cast<std::size_t>(kept), "problème qui reviendra", "problèmes qui reviendront"), right.x + 28, right.y + (tall() ? 74 : 92), 19, ink, Align::Left, Plain, right.w - 40);
        drawStart(app, due, !all.empty());
    }

    // Les réussites, et le jour de la prochaine fois.
    static void drawCard(App& app, const SDL_Rect& rect, const Card& card, bool learned, bool focused, SDL_Color ink) {
        const Theme& t = app.theme();
        const int right = rect.x + rect.w - (tall() ? 18 : 28), up = tall() ? 10 : 0;
        app.gfx.middle(say("{0} sur {1}", {std::to_string(card.step), std::to_string(static_cast<int>(Mistake::Learned))}), right, rect.y + 34 - up, 18, ink, Align::Right, Bold, 130);
        gauge(app, {right - 130, rect.y + 52 - up, 130, 16}, card.step / static_cast<float>(Mistake::Learned), focused ? ink : Good, mix(focused && !tall() ? t.accent : t.card, ink, 0.2F));
        app.gfx.middle(learned ? tr("Comprise") : dueText(card), right, rect.y + 96 - 2 * up, tall() ? 16 : 18, ink, Align::Right, Plain, tall() ? 140 : 230);
    }
    static constexpr int ShortestGame = 10;

    // La plus récente en haut.
    static const Mistake& at(const App& app, int index) { return app.revisions.mistakes()[app.revisions.mistakes().size() - 1 - static_cast<std::size_t>(index)]; }

    void practise(App& app, std::vector<std::string> positions) {
        review_.reset();  // le moteur sera pris par la vérification des coups
        app.push(std::make_unique<MistakeScreen>(std::move(positions)));
    }

    std::vector<int> pending(const App& app) const {
        std::vector<int> ids;
        for (auto game = app.history.games().rbegin(); game != app.history.games().rend(); ++game) {
            if (game->sided && !game->reviewed() && game->plies() >= ShortestGame && std::find(skipped_.begin(), skipped_.end(), game->id) == skipped_.end()) ids.push_back(game->id);
        }
        return ids;
    }

    // Une partie après l'autre, de la plus récente à la plus ancienne.
    void analyse(App& app) {
        if (review_) {
            const float shown = steady_.follow(review_->progress(), 1.0 / static_cast<double>(review_->record().size() + 1), app.now(), app.motion.still);
            if (shown < 1 || !review_->ready()) return;
            const FinishedGame* game = app.history.find(id_);
            if (game != nullptr) {
                app.revisions.collect(review_->record(), review_->verdict(), game->human, opponentName(*game), game->date);
                if (game->kind != FinishedGame::Training) app.skills.addBrilliant(review_->side(game->human).count[static_cast<std::size_t>(Quality::Brilliant)]);
                app.history.reviewed(id_, review_->side(Color::White).accuracy, review_->side(Color::Black).accuracy);
            }
            review_.reset();
        }
        const std::vector<int> ids = pending(app);
        if (ids.empty()) return;
        id_ = ids.front();
        const FinishedGame& game = *app.history.find(id_);
        name_ = say("Contre {0}", {opponentName(game)}) + ", " + dayText(game.date);
        try {
            review_ = std::make_unique<GameReview>(recordOf(game), app.openings, 80000);
            steady_ = {};
        } catch (const std::exception&) {
            skipped_.push_back(id_);
        }
    }

    ScrollList list_;
    int tab_ = 0;
    std::vector<Row> rows_;
    std::string stamp_;
    std::unique_ptr<GameReview> review_;
    Steady steady_;
    std::vector<int> skipped_;  // parties illisibles
    int id_ = 0;
    std::string name_;
};

}  // namespace

std::string opponentName(const FinishedGame& game) {
    if (game.opponent.empty()) return {};
    return game.kind == FinishedGame::Lichess ? game.opponent : botByKey(game.opponent).name;
}

ReviewSetup reviewOf(const FinishedGame& game) {
    ReviewSetup setup;
    setup.record = recordOf(game);
    setup.white.name = "Blancs";
    setup.black.name = "Noirs";
    if (game.sided) {
        const bool white = game.human == Color::White;
        (white ? setup.white : setup.black).name = "Vous";
        ReviewSetup::Player& other = white ? setup.black : setup.white;
        other.name = opponentName(game);
        if (game.kind != FinishedGame::Lichess) {
            other.detail = std::to_string(botByKey(game.opponent).elo);
            other.bot = botByKey(game.opponent).key;
        }
        setup.mine = game.human;
        setup.flipped = !white;
    }
    setup.outcome = endText(statusOf(game));
    setup.game = game.id;
    setup.opponent = opponentName(game);
    setup.date = game.date;
    return setup;
}

std::unique_ptr<Screen> makeHistoryScreen() { return std::make_unique<HistoryScreen>(); }
std::unique_ptr<Screen> makeMistakesReview(std::vector<std::string> positions) { return std::make_unique<MistakeScreen>(std::move(positions)); }
std::unique_ptr<Screen> makeMistakesScreen() { return std::make_unique<MistakesScreen>(); }
