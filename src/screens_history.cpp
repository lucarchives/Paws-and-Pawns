// Parties jouées, et erreurs à revoir.
#include "board_view.hpp"
#include "bots.hpp"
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
        list_.view = {26, 100, 1228, 556};
        list_.itemHeight = 94;
        if (shown_.empty()) {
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
        const SDL_Color ink = choice(app, rect, index == list.focus);
        const int middle = rect.y + rect.h / 2, high = rect.y + 31, low = rect.y + 62;
        // Le portrait, coupé aussi par le bord de la liste.
        const SDL_Rect face{rect.x, rect.y, 100, rect.h};
        if (!game.opponent.empty() && game.kind != FinishedGame::Lichess) avatar(app, game.opponent, face, groundOf(app, game.opponent));
        else plainCat(app, game.kind == FinishedGame::Lichess ? "chat/cote" : game.kind == FinishedGame::Training ? "chat/lun" : "chat/vus", face, ink::Pink);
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
        app.toast(file.empty() ? tr("Écriture impossible sur la carte SD") : say("Enregistré : {0}", {"switch/PawsAndPawns/" + file}));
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
            if (!board_.cancel()) app.pop();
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
                board_.hint = best_.from;
                app.audio.play("indice");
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
        const SDL_Rect scene{SidePanel.x, 0, SidePanel.w, 264};
        if (checking) stage(app, scene, ink::Pink, "court/bas", upper(tr("Hum...")), Jaw::Flat);
        else if (solved_) stage(app, scene, missed_ ? ink::Lilac : t.accent, missed_ ? "court/lun" : "court/joi", upper(tr(revealed_ ? "Voilà" : "Bravo !")), missed_ ? Jaw::Flat : Jaw::Grin);
        else if (refused) stage(app, scene, ink::Red, "court/eff", upper(tr("Non !")), Jaw::Pout);
        else stage(app, scene, ink::Pink, "court/dou", upper(tr("Cherchez")));

        const SDL_Color ink = panel(app, scene.h);
        medal(app, mistake_->quality, {PanelLeft, 284, 50, 50});
        app.gfx.middle(say("Vous aviez joué {0}", {app.san(chess::toSan(start_, played_))}), PanelLeft + 66, 298, 34, ink, Align::Left, Title, PanelWidth - 66);
        const std::string where = mistake_->opponent.empty() ? dayText(mistake_->date) : say("Contre {0}", {mistake_->opponent}) + ", " + dayText(mistake_->date);
        app.gfx.middle(where, PanelLeft + 66, 326, 17, t.soft, Align::Left, Plain, PanelWidth - 66);
        const bool white = start_.sideToMove == Color::White;
        app.gfx.circle(PanelLeft + 10, 362, 10, ink::Cream);
        if (!white) app.gfx.circle(PanelLeft + 10, 362, 8, ink::Night);
        app.gfx.middle(white ? "Vous avez les Blancs" : "Vous avez les Noirs", PanelLeft + 30, 362, 18, ink, Align::Left, Plain, 240);
        app.gfx.middle(say("Erreur {0} sur {1}", {std::to_string(index_ + 1), std::to_string(positions_.size())}), PanelRight, 362, 18, t.accent, Align::Right, Bold, 210);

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
        strip(app, 390, title, text, solved_ && !missed_ ? Good : refused ? ink::Red : t.raised);
        const std::string more = solved_ && other_ ? say("Meilleur : {0}", {app.san(chess::toSan(start_, best_))}) : mistake_->seen > 1 ? say("Commise {0} fois", {std::to_string(mistake_->seen)}) : std::string();
        app.gfx.middle(more, PanelLeft, 494, 19, t.soft, Align::Left, Plain, PanelWidth);
        if (solved_) goButton(app, 556, index_ + 1 < positions_.size() ? "Erreur suivante" : "Terminer", NextZone);
        std::vector<Hint> commands;
        if (solved_) commands = {{Action::Confirm, index_ + 1 < positions_.size() ? "Suivant" : "Terminer"}};
        else commands = {{Action::X, "Indice"}, {Action::Y, "Solution"}};
        commands.push_back({Action::Back, "Retour"});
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
        app.toast(say("Révision terminée : {0} sur {1} du premier coup", {std::to_string(found_), std::to_string(positions_.size())}));
        app.pop();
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
        board_.reject(move.to);
        app.audio.play("faux");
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
        const auto& all = app.revisions.mistakes();
        const bool start = input.action == Action::Plus || (input.tapped && app.hit(input.x, input.y) == StartId);
        if (start) {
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
        const std::size_t due = app.revisions.dueMistakes(today()).size();
        column(app, due > 0 ? "chat/dou" : "chat/joi", {std::to_string(due), due > 0 ? Jaw::Pout : Jaw::Grin}, "À revoir", "Vos erreurs reviennent, jusqu'à être comprises.");
        title(app, "Mes erreurs", Content.x);

        list_.view = {424, 108, 830, 274};
        list_.itemHeight = 141;
        if (all.empty()) {
            const SDL_Rect box{424, 108, 830, 274};
            const SDL_Color ink = tile(app, box, t.card);
            const int used = app.gfx.paragraph("Aucune erreur enregistrée pour l'instant", box.x + 28, box.y + 30, box.w - 56, 54, ink, 120, Align::Left, Title);
            app.gfx.paragraph("Vos propres erreurs deviennent des problèmes, qui reviennent quelques jours plus tard.", box.x + 28, box.y + 46 + used, box.w - 56, 20, ink, 80);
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
            app.gfx.middle(number + app.san(chess::toSan(position, *chess::parseUci(mistake.played))), rect.x + 106, rect.y + 50, 54, ink, Align::Left, Title, 440);
            app.gfx.middle(mistake.opponent.empty() ? dayText(mistake.date) : say("Contre {0}", {mistake.opponent}) + ", " + dayText(mistake.date),
                           rect.x + 106, rect.y + 96, 19, ink, Align::Left, Plain, 440);
            // Une dent par réussite.
            for (int k = 0; k < Mistake::Learned; ++k) {
                fang(app, {rect.x + rect.w - 22 - (Mistake::Learned - k) * 32, rect.y + 34, 26, 34}, k < mistake.card.step ? Good : mix(i == list_.focus ? t.accent : t.card, ink, 0.2F), 9);
            }
            app.gfx.middle(mistake.learned() ? tr("Comprise") : dueText(mistake.card), rect.x + rect.w - 28, rect.y + 96, 18, ink, Align::Right, Plain, 230);
        }
        app.gfx.clip(nullptr);
        list_.drawBar(app, static_cast<int>(all.size()));

        const SDL_Rect left{424, 392, 410, 120}, right{844, 392, 410, 120};
        const SDL_Color ink = tile(app, left, t.deep);
        tile(app, right, t.deep);
        const int learned = app.revisions.learned();
        app.gfx.middle(std::to_string(learned), left.x + 28, left.y + 46, 56, t.accent);
        app.gfx.middle(learned == 1 ? "erreur comprise" : "erreurs comprises", left.x + 28, left.y + 92, 19, ink, Align::Left, Plain, 354);
        const std::size_t waiting = pending(app).size();
        if (waiting == 0) {
            const auto read = std::count_if(app.history.games().begin(), app.history.games().end(), [](const FinishedGame& game) { return game.reviewed(); });
            app.gfx.middle(std::to_string(read), right.x + 28, right.y + 46, 56, t.accent);
            app.gfx.middle(read == 1 ? "partie analysée" : "parties analysées", right.x + 28, right.y + 92, 19, ink, Align::Left, Plain, 354);
        } else {
            app.gfx.middle(say("{0} à analyser", {plural(waiting, "partie", "parties")}), right.x + 28, right.y + 34, 30, t.accent, Align::Left, Title, 354);
            app.gfx.middle(name_, right.x + 28, right.y + 66, 17, ink, Align::Left, Plain, 354);
            app.gfx.fill({right.x + 28, right.y + 90, 354, 12}, t.raised);
            app.gfx.fill({right.x + 28, right.y + 90, static_cast<int>(354 * (review_ ? review_->progress() : 0)), 12}, t.accent);
        }
        const SDL_Rect go{424, 522, 830, 134};
        const SDL_Color verb = tile(app, go, due > 0 ? t.accent : t.raisedToo);
        app.gfx.middle(due > 0 ? "Commencer" : "Rien à revoir aujourd'hui", go.x + 32, go.y + 67, due > 0 ? 76 : 50, verb, Align::Left, Title, 680);
        if (due > 0) key(app, "+", go.x + go.w - 62, go.y + 67, 28, t.deep, t.onDeep);
        app.zone(go, StartId);
        std::vector<Hint> commands{{Action::Plus, "Commencer"}};
        if (!all.empty()) commands.insert(commands.end(), {{Action::Confirm, "Revoir celle-ci"}, {Action::X, "Oublier"}});
        commands.push_back({Action::Back, "Retour"});
        footer(app, commands, Content.x);
    }

private:
    static constexpr int StartId = 5000;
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
            if (!review_->ready()) return;
            const FinishedGame* game = app.history.find(id_);
            if (game != nullptr) {
                app.revisions.collect(review_->record(), review_->verdict(), game->human, opponentName(*game), game->date);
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
        } catch (const std::exception&) {
            skipped_.push_back(id_);
        }
    }

    ScrollList list_;
    std::unique_ptr<GameReview> review_;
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
std::unique_ptr<Screen> makeMistakesScreen() { return std::make_unique<MistakesScreen>(); }
