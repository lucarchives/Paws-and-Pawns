// Problèmes contre la montre : 3 minutes, 5 minutes, ou sans pendule. Trois erreurs arrêtent la série.
#include "board_view.hpp"
#include "online.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cmath>

namespace {

using chess::Color;

constexpr int Lives = 3;
struct RushMode {
    const char* name;
    const char* detail;
    int seconds;  // 0 : sans pendule
};
constexpr RushMode Modes[3] = {
    {"3 minutes", "Le plus possible en trois minutes. Trois erreurs, et c'est fini.", 180},
    {"5 minutes", "Un peu plus de temps pour réfléchir. Toujours trois erreurs au maximum.", 300},
    {"Survie", "Sans pendule : allez le plus loin possible avant la troisième erreur.", 0},
};

class RushGameScreen : public Screen {
public:
    explicit RushGameScreen(int mode) : mode_(mode), left_(Modes[mode].seconds * 1000L) {}

    const GameRecord* record() const override { return &record_; }

    void update(App& app, const Input& input) override {
        if (!started_) {
            started_ = true;
            seen_ = app.settings.solvedIds;
            app.audio.play("debut");
            next(app);
        }
        if (over_) return finished(app, input);
        if (input.action == Action::Back) {
            if (!input.direct && board_.cancel()) return;
            return app.ask("Arrêter la série ?", "Votre score actuel sera gardé.", {"Continuer", "Arrêter"},
                           [this, &app](int choice) { if (choice == 1) stop(app); });
        }
        clock(app);
        if (over_) return;
        const bool myTurn = (record_.size() % 2 == 1) == puzzle_.opponentFirst;
        if (failedAt_ != 0) {
            // La bonne réponse reste affichée un instant.
            if (app.now() - failedAt_ > 1100) {
                if (static_cast<int>(missed_.size()) >= Lives) stop(app);
                else next(app);
            }
        } else if (record_.size() == puzzle_.moves.size()) {
            if (app.now() - turnAt_ > 260) next(app);
        } else if (myTurn) {
            if (const auto move = board_.update(app, input, true)) answer(app, *move);
        } else if (app.now() - turnAt_ > (record_.size() == 0 ? 350U : 260U)) {
            advance(app);
        }
        board_.show(app, record_);
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        if (tall() && !over_) place.keys = ScreenHeight - SafeBottom - 8, share(310);  // rien à toucher sous l'échiquier
        board_.draw(app, !over_);
        const SDL_Rect scene = sceneOf(300);
        const int lost = std::min(Lives, static_cast<int>(missed_.size()));
        const bool timed = Modes[mode_].seconds > 0;
        // Trois yeux : chaque erreur en ferme un.
        if (over_) stage(app, scene, record_broken_ ? t.accent : app.theme().dark, record_broken_ ? "court/joi" : "court/las", upper(tr(record_broken_ ? "Record !" : "Fini !")), record_broken_ ? Jaw::Grin : Jaw::Flat);
        else stage(app, scene, failedAt_ != 0 || (timed && left_ < 20000) ? ink::Red : app.theme().stage, "court/trois-" + std::to_string(lost), timed ? clockText(left_) : std::to_string(solved_), failedAt_ != 0 ? Jaw::Pout : Jaw::Grin);

        below(app, 300);
        const SDL_Color ink = panel(app, 300);
        const bool packed = tight(300);
        const int head = tall() ? 342 : 364;
        const int width = app.gfx.middle(std::to_string(solved_), PanelLeft, head, tall() ? 90 : 130, t.accent);
        const int x = PanelLeft + width + 22, room = PanelRight - x;
        app.gfx.middle(plural(static_cast<std::size_t>(solved_), "problème résolu", "problèmes résolus").substr(std::to_string(solved_).size() + 1), x, head - (tall() ? 12 : 16), tall() ? 36 : 42, ink, Align::Left, Title, room);
        app.gfx.middle(say("Votre record : {0}", {std::to_string(app.settings.rushBest[mode_])}), x, head + (tall() ? 20 : 22), 19, t.soft, Align::Left, Plain, room);

        // La série : une bouche par problème.
        const int columns = 14, rows = over_ || packed ? 1 : 2, trail = tall() ? 386 : 436;
        const int first = std::max(0, (static_cast<int>(trail_.size()) - columns * rows + columns - 1) / columns * columns);
        for (int i = first; i < static_cast<int>(trail_.size()) && !(packed && over_); ++i) {
            const int k = i - first;
            result(app, {PanelLeft + k % columns * 36, trail + k / columns * 36, 33, 30}, trail_[i] ? 1 : -1);
        }
        if (over_) {
            const std::pair<const char*, std::string> facts[2] = {
                {"Difficulté atteinte", hardest_ == 0 ? "−" : std::to_string(hardest_)}, {"Ratés", std::to_string(missed_.size())}};
            for (int i = 0; i < 2; ++i) {
                const SDL_Rect rect{PanelLeft + i * (PanelWidth + 8) / 2, KeysTop - (tall() ? 138 : 150), (PanelWidth - 8) / 2, 56};
                const SDL_Color word = tile(app, rect, t.raised);
                app.gfx.middle(facts[i].first, rect.x + 14, rect.y + 28, 17, word, Align::Left, Plain, 140);
                app.gfx.middle(facts[i].second, rect.x + rect.w - 14, rect.y + 28, 34, word, Align::Right, Title, 86);
            }
            const SDL_Rect again{PanelLeft, KeysTop - (tall() ? 74 : 82), PanelWidth, 68};
            const SDL_Color word = tile(app, again, t.accent);
            app.gfx.middle("Rejouer", again.x + 24, again.y + 34, 44, word);
            key(app, "A", again.x + again.w - 42, again.y + 34, 20, t.deep, t.onDeep);
            app.zone(again, AgainZone);
        } else {
            const bool white = mySide() == Color::White;
            const std::string line = failedAt_ != 0 ? say("Il fallait jouer {0}", {app.san(record_.sans().empty() ? "" : record_.sans().back())})
                                                    : tr(white ? "Trait aux Blancs" : "Trait aux Noirs") + ", " + say("difficulté {0}", {std::to_string(puzzle_.rating)});
            const SDL_Rect strip{PanelLeft, packed ? 424 : tall() ? 462 : 516, PanelWidth, 44};
            const SDL_Color word = tile(app, strip, failedAt_ != 0 ? ink::Red : t.raised);
            app.gfx.middle(line, strip.x + 16, strip.y + 22, 19, word, Align::Left, Bold, PanelWidth - 32);
            app.gfx.paragraph("Trois yeux, trois chances : chaque erreur en ferme un.", PanelLeft, strip.y + (tall() ? 52 : 58), PanelWidth, 18, t.soft, tall() ? KeysTop - strip.y - 56 : 50);
        }
        std::vector<Hint> commands;
        if (over_) {
            commands.push_back({Action::Confirm, "Rejouer"});
            if (!missed_.empty()) commands.push_back({Action::X, "Revoir les ratés"});
        }
        commands.push_back({Action::Back, over_ ? "Quitter" : "Arrêter"});
        keys(app, commands, over_);
    }

private:
    static constexpr int AgainZone = 700;

    Color mySide() const {
        const Color first = puzzle_.start.sideToMove;
        return !puzzle_.opponentFirst ? first : first == Color::White ? Color::Black : Color::White;
    }

    void clock(App& app) {
        const Uint32 elapsed = lastAt_ == 0 ? 0 : app.now() - lastAt_;
        lastAt_ = app.now();
        // Un long trou, c'est un dialogue ou la console en veille.
        if (Modes[mode_].seconds == 0 || elapsed > 1000) return;
        left_ = std::max(0L, left_ - static_cast<long>(elapsed));
        lastSeconds(app, left_, second_);
        if (left_ == 0) stop(app);
    }

    void next(App& app) {
        // De plus en plus dur : on part bien en dessous de tout le monde.
        const int target = std::min(2600, 500 + solved_ * 32);
        if (!app.puzzles.pick({}, target, seen_, app.random, puzzle_)) return stop(app);
        seen_.insert(puzzle_.id);
        record_ = GameRecord(puzzle_.start);
        board_.reset();
        board_.flipped = mySide() == Color::Black;
        board_.hint = board_.wrong = -1;
        failedAt_ = 0;
        turnAt_ = app.now();
    }

    void advance(App& app) {
        record_.play(puzzle_.moves[record_.size()]);
        turnAt_ = app.now();
    }

    void answer(App& app, const chess::Move& move) {
        if (!(move == puzzle_.moves[record_.size()])) {
            // Un autre mat vaut la solution.
            chess::Position after = record_.last();
            chess::Undo undo;
            chess::makeMove(after, move, undo);
            if (!chess::isInCheck(after, after.sideToMove) || !chess::legalMoves(after).empty()) {
                missed_.push_back(puzzle_);
                app.revisions.puzzle(puzzle_.id, false, today(), todayText());
                trail_.push_back(false);
                board_.cancel();
                advance(app);
                failedAt_ = std::max<Uint32>(1, app.now());
                app.audio.play("faux", 1, 1, 150), app.feel(App::Mood::Sorry, 150);
                return;
            }
            puzzle_.moves.resize(record_.size());
            puzzle_.moves.push_back(move);
        }
        advance(app);
        if (record_.size() < puzzle_.moves.size()) return;
        ++solved_;
        app.audio.play("juste", 1, 1, 150), app.feel(App::Mood::Happy, 150);
        hardest_ = std::max(hardest_, puzzle_.rating);
        trail_.push_back(true);
    }

    void stop(App& app) {
        if (over_) return;
        over_ = true;
        board_.cancel();
        int& best = app.settings.rushBest[mode_];
        record_broken_ = solved_ > best;
        if (record_broken_) {
            best = solved_;
            app.settings.save();
        }
        app.audio.play(record_broken_ ? "victoire" : "nulle");
    }

    void finished(App& app, const Input& input) {
        if (input.action == Action::Back) return app.leave("Quitter l'exercice ?");
        if (input.action == Action::X && !missed_.empty()) return app.push(makePuzzlesScreen(missed_));
        if (input.action == Action::Confirm || (input.tapped && app.hit(input.x, input.y) == AgainZone)) {
            return app.replace(std::make_unique<RushGameScreen>(mode_));
        }
        board_.show(app, record_);
    }

    int mode_;
    long left_;
    Puzzle puzzle_;
    GameRecord record_;
    BoardView board_;
    std::unordered_set<std::string> seen_;
    std::vector<Puzzle> missed_;
    std::vector<bool> trail_;
    int solved_ = 0, hardest_ = 0, second_ = -1;
    bool started_ = false, over_ = false, record_broken_ = false;
    Uint32 turnAt_ = 0, failedAt_ = 0, lastAt_ = 0;
};

class RushScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        const int chosen = focus_.update(app, input);
        if (chosen >= 0) app.push(std::make_unique<RushGameScreen>(chosen));
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        if (tall()) title(app, "Contre la montre");
        else header(app, "Contre la montre", "Des problèmes de plus en plus durs, à la suite");
        const std::string words[3] = {say("{0} min", {"3"}), say("{0} min", {"5"}), tr("Survie")};
        for (int i = 0; i < 3; ++i) {
            const int step = tall() ? std::min(270, (Content.h - 40) / 3) : 0;
            const SDL_Rect rect = tall() ? SDL_Rect{16, Content.y + i * step, 250, step - 8} : SDL_Rect{26 + i * 412, 96, 404, 330};
            const SDL_Rect caption = tall() ? SDL_Rect{266, rect.y, 278, rect.h} : SDL_Rect{rect.x, 426, 404, 146}, whole = tall() ? SDL_Rect{16, rect.y, 528, rect.h} : SDL_Rect{rect.x, 96, 404, 476};
            catTile(app, rect, i == 0 ? app.theme().stage : i == 1 ? app.theme().accent : ink::Cream, i == 2 ? "chat/trois" : i == 0 ? "chat/eff" : "chat/dou", upper(words[i]), Jaw::Grin, i == 0 ? "signe/eclairs" : "");
            const SDL_Color ink = pick(app, caption, focus_.id == i, t.deep);
            app.gfx.paragraph(Modes[i].detail, caption.x + 22, caption.y + (tall() ? 22 : 14), caption.w - 44, tall() ? 20 : 18, ink, caption.h - 74);
            app.gfx.middle("Record", caption.x + 22, caption.y + caption.h - 30, 19, ink, Align::Left, Plain, 200);
            app.gfx.middle(std::to_string(app.settings.rushBest[i]), caption.x + caption.w - 22, caption.y + caption.h - 32, 46, ink, Align::Right, Title, 140);
            if (focus_.id == i) frame(app, whole);
            app.zone(whole, i);
        }
        if (tall()) app.gfx.paragraph("Votre niveau tactique ne change pas dans ce mode.", 16, Content.y + std::min(270, (Content.h - 40) / 3) * 3 + 6, 528, 19, t.onBack);
        else note(app, "Votre niveau tactique ne change pas dans ce mode.", 26, 612, 1228);
        footer(app, {{Action::Confirm, "Commencer"}, {Action::Back, "Retour"}});
    }

private:
    Focus focus_;
};

}  // namespace

std::unique_ptr<Screen> makeRushScreen() { return std::make_unique<RushScreen>(); }
