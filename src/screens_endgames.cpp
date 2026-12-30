// Finales : la liste, et une finale jouée jusqu'au bout contre Stockfish.
#include "board_view.hpp"
#include "endgames.hpp"
#include "live_review.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>

namespace {

using chess::Color;

chess::PieceType typeOf(char letter) {
    switch (letter) {
        case 'K': return chess::PieceType::King;
        case 'Q': return chess::PieceType::Queen;
        case 'R': return chess::PieceType::Rook;
        default: return chess::PieceType::Pawn;
    }
}

// Les pièces en présence : les vôtres, puis celles d'en face.
void drawPieces(App& app, const Endgame& endgame, int right, int y, int size) {
    const std::string all = endgame.pieces;
    const int step = tall() ? size * 9 / 10 : size * 3 / 4, gap = size / 3, width = static_cast<int>(all.size() - 1) * step + gap + size - step;
    int x = right - width;
    // Sur une tuile foncée, les pièces noires ne se voient que posées sur une case.
    if (darkColor(app.theme().card)) app.gfx.fill({x - 6, y - size / 2 - 3, width + 12, size + 6}, app.theme().dark);
    const Color own = endgame.starts.empty() || std::string(endgame.starts.front()).find(" w ") != std::string::npos ? Color::White : Color::Black;
    Color color = own;
    for (const char letter : all) {
        if (letter == ' ') {
            x += gap;
            color = own == Color::White ? Color::Black : Color::White;
            continue;
        }
        app.gfx.piece({typeOf(letter), color}, {x, y - size / 2, size, size});
        x += step;
    }
}

class EndgamesScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (first_) {  // reprendre à la première qui résiste
            first_ = false;
            for (int i = 0; i < static_cast<int>(endgames().size()); ++i) {
                if (app.settings.endgameBest.count(endgames()[static_cast<std::size_t>(i)].key) > 0) continue;
                focus_.id = i;
                break;
            }
        }
        if (sort_.update(app, input)) {
            const std::vector<int> shown = list(app);
            if (std::find(shown.begin(), shown.end(), focus_.id) == shown.end()) focus_.id = shown.empty() ? 0 : shown.front();
            return;
        }
        if (input.action == Action::Back) return app.pop();
        if (tall()) sheet_.update(input);
        const int chosen = focus_.update(app, input);
        if (chosen >= 0 && chosen < static_cast<int>(endgames().size())) app.push(makeEndgameScreen(endgames()[static_cast<std::size_t>(chosen)]));
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const auto& won = app.settings.endgameBest;
        const auto done = std::count_if(endgames().begin(), endgames().end(), [&](const Endgame& one) { return won.count(one.key) > 0; });
        column(app, "chat/cote", {upper(tr("Finales")), Jaw::Grin}, say("{0} sur {1}", {plural(static_cast<std::size_t>(done), "finale", "finales"), std::to_string(endgames().size())}),
               "Jouez-les jusqu'au bout : Stockfish se défend de son mieux.");
        title(app, "Finales", Content.x, 400);
        SortPanel::tag(app, tall() ? cornerTag() : SDL_Rect{974, 24, 280, 50}, t.deep);
        const int from = tall() ? sheet_.begin(app) : 0;
        const std::vector<int> shown = list(app);
        if (shown.empty()) app.gfx.paragraph("Aucune finale de cette difficulté. Appuyez sur − pour en afficher d'autres.", Content.x, tall() ? from + 10 : 130, Content.w, 22, t.onBack);
        for (std::size_t k = 0; k < shown.size(); ++k) {
            const Endgame& one = endgames()[static_cast<std::size_t>(shown[k])];
            const SDL_Rect rect = tall() ? SDL_Rect{16, from + static_cast<int>(k) * 140, 528, 132} : SDL_Rect{424 + static_cast<int>(k % 2) * 420, 92 + static_cast<int>(k / 2) * 142, 410, 132};
            const bool focused = focus_.id == shown[k] && !tall(), other = tall() ? k % 2 == 1 : (k / 2 + k) % 2 == 1;
            const SDL_Color ink = choice(app, rect, focused, other);
            const SDL_Color ground = focused ? t.accent : other ? t.other : t.card;
            app.gfx.middle(one.name, rect.x + 22, rect.y + 34, 40, ink, Align::Left, Title, 290);
            difficulty(app, levelOf(one.level), rect.x + rect.w - 18, rect.y + 34, 34, ink, ground);
            const auto best = won.find(one.key);
            app.gfx.middle(best == won.end() ? "À jouer" : "Réussie", rect.x + 22, rect.y + 78, 19, ink, Align::Left, Bold, 190);
            if (best != won.end()) app.gfx.middle(best->second > 0 ? say("en {0}", {plural(static_cast<std::size_t>(best->second), "coup", "coups")}) : tr("avec de l'aide"), rect.x + 22, rect.y + 104, 17, ink, Align::Left, Plain, 190);
            drawPieces(app, one, rect.x + rect.w - (tall() ? 10 : 16), rect.y + 92, 62);
            app.zone(rect, shown[k]);
        }
        if (tall()) sheet_.end(app, from + static_cast<int>(shown.size()) * 140);
        footer(app, {{Action::Confirm, "Jouer"}, {Action::Minus, "Trier"}, {Action::Back, "Retour"}}, 424);
        sort_.draw(app);
    }

private:
    static std::vector<int> list(const App& app) {
        std::vector<int> items;
        for (int i = 0; i < static_cast<int>(endgames().size()); ++i) items.push_back(i);
        return SortPanel::order(app, items, [](int i) { return levelOf(endgames()[static_cast<std::size_t>(i)].level); });
    }

    SortPanel sort_;
    Sheet sheet_;
    Focus focus_;
    bool first_ = true;
};

class EndgameScreen : public Screen {
public:
    explicit EndgameScreen(const Endgame& endgame) : endgame_(endgame), goal_(parseGoal(endgame.goal)) {}

    const GameRecord* record() const override { return &record_; }

    void update(App& app, const Input& input) override {
        if (!started_) {
            started_ = true;
            begin(endgameStart(endgame_, app.random));
        }
        if (input.action == Action::Back) {
            if (input.direct || !board_.cancel()) app.leave("Quitter l'exercice ?");
            return;
        }
        if (input.action == Action::X && record_.atEnd()) return undo(app);
        // R avance dans les coups passés. Il ne change de position qu'avant le premier coup : un appui de trop ne perd rien.
        if (input.action == Action::X || input.action == Action::L || (input.action == Action::R && record_.size() > 0)) {
            browse(record_, input.action == Action::X ? Action::ZR : input.action);
            board_.arrow.reset();
            return board_.show(app, record_);
        }
        if (const auto ply = moves_.update(app, input, record_)) record_.goTo(*ply);
        if (input.action == Action::R) return begin(endgameStart(endgame_, app.random, record_.keyAt(0)));
        const bool over = result_ != PracticeResult::Ongoing;
        if (input.action == Action::Y && !over) {
            advice_ = !advice_;
            helped_ = helped_ || advice_;
        }
        if (over) {
            const bool touched = input.tapped && app.hit(input.x, input.y) == NextZone;
            if (touched || input.action == Action::Confirm) {
                if (result_ == PracticeResult::Success && onDone) return app.completed();
                return begin(result_ == PracticeResult::Success ? endgameStart(endgame_, app.random, record_.keyAt(0)) : record_.at(0));
            }
            return board_.show(app, record_);
        }
        live_.update(record_, app.openings, false);
        const bool mine = record_.size() % 2 == 0;
        const Evaluation* now = live_.position(record_.size());
        if (const auto move = board_.update(app, input, mine && record_.atEnd())) {
            record_.play(*move);
            turnAt_ = app.now();
        } else if (!mine && record_.atEnd() && now != nullptr && now->best && app.now() - turnAt_ > 500) {
            record_.play(*now->best);
        }
        board_.show(app, record_);
        board_.arrow.reset();
        const Evaluation* last = live_.position(record_.size());
        if (advice_ && last != nullptr && record_.size() % 2 == 0 && record_.atEnd()) board_.arrow = last->best;
        if (last != nullptr) slipped_ = !holds() && record_.size() > 0 && mySide() * last->score < 200;
        result_ = judgeGoal(goal_, record_, last == nullptr ? std::nullopt : std::optional(last->score));
        if (result_ != PracticeResult::Ongoing) finish(app);
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const bool success = result_ == PracticeResult::Success, failure = result_ == PracticeResult::Failure, mine = record_.size() % 2 == 0;
        const bool warned = slipped_ && !success && !failure;
        board_.draw(app, !success && !failure);
        const SDL_Rect scene = sceneOf(224);
        if (success) stage(app, scene, t.accent, "court/joi", upper(tr("Bravo !")));
        else if (failure) stage(app, scene, ink::Red, "court/las", upper(tr("Raté")), Jaw::Pout);
        else if (warned) stage(app, scene, ink::Red, "court/eff", upper(tr("Aïe !")), Jaw::Pout);
        else stage(app, scene, app.theme().stage, mine ? "court/vus" : "court/bas", upper(tr(mine ? "À vous" : "Hum...")), mine ? Jaw::Grin : Jaw::Flat);

        below(app, 224);
        const SDL_Color ink = panel(app, 224);
        const bool ended = success || failure, packed = tight(224);
        const int head = tall() ? 248 : 258;
        const int cats = difficulty(app, levelOf(endgame_.level), PanelRight, head - 2, 34, ink, t.deep);
        app.gfx.middle(endgame_.name, PanelLeft, head, tall() ? 38 : 44, ink, Align::Left, Title, PanelWidth - cats - 20);
        const int ribbon = tall() && !ended && KeysTop - 82 - 302 >= 110 ? 54 : 0;  // la ligne des coups
        const int strips = tall() ? KeysTop - 82 - (ended ? 70 : ribbon) : 428;
        if (strips > head + 42) app.gfx.middle(goalText(goal_), PanelLeft, head + (tall() ? 30 : 36), 19, t.accent, Align::Left, Bold, PanelWidth);
        const SDL_Rect box{PanelLeft, tall() ? 294 : 314, PanelWidth, tall() ? strips - 8 - 294 : 104};
        if (box.h >= 40) app.gfx.paragraph(endgame_.method, box.x + 18, box.y + (packed ? 8 : 14), box.w - 36, 18, tile(app, box, t.raised), box.h - (packed ? 12 : 20));

        const int played = static_cast<int>(record_.size() + 1) / 2;
        std::string line1, line2;
        if (success) line1 = holds() ? tr("La nulle est tenue !") : say("Réussi en {0} !", {plural(static_cast<std::size_t>(played), "coup", "coups")});
        else if (failure) line1 = tr(holds() ? "La nulle s'est échappée" : "La victoire s'est échappée");
        else if (warned) line1 = tr("La victoire s'échappe");
        else line1 = mine ? say("À vous, coup {0}", {std::to_string(record_.size() / 2 + 1)}) : tr("Stockfish réfléchit...");
        const auto best = app.settings.endgameBest.find(endgame_.key);
        if (failure || warned) line2 = tr("X pour annuler votre dernier coup");
        else if (success && helped_) line2 = tr("Avec de l'aide. Et sans, la prochaine fois ?");
        else if (best != app.settings.endgameBest.end() && best->second > 0) line2 = say("Votre record : {0}", {plural(static_cast<std::size_t>(best->second), "coup", "coups")});
        else line2 = tr("Prenez votre temps, il n'y a pas de pendule.");
        strip(app, strips, line1, line2, success ? Good : failure || warned ? ink::Red : t.raised);

        if (ended) goButton(app, tall() ? KeysTop - 70 : 560, failure ? "Recommencer" : onDone ? "Terminer" : "Une autre position", NextZone);
        moves_.view = tall() ? SDL_Rect{0, KeysTop - 54, ScreenWidth, ribbon > 0 ? 50 : 0} : SDL_Rect{PanelLeft - 12, 512, PanelWidth + 24, (ended ? 552 : 624) - 512};
        moves_.draw(app, record_);
        std::vector<Hint> commands{{Action::X, "Annuler"}, {Action::Y, advice_ ? "Masquer" : "Aide"}, {Action::Back, "Quitter"}};
        if (!record_.atEnd()) commands = {{Action::X, "Dernier coup"}, {Action::L, "Reculer"}, {Action::R, "Avancer"}, {Action::Back, "Quitter"}};
        else if (record_.size() > 0) commands.insert(commands.begin(), {Action::L, "Reculer"});
        else commands.insert(commands.end() - 1, {Action::R, "Autre position"});
        keys(app, commands, !record_.atEnd());
    }

private:
    static constexpr int NextZone = 700;

    bool holds() const { return goal_.kind == PracticeGoal::Kind::Draw; }
    int mySide() const { return record_.at(0).sideToMove == Color::White ? 1 : -1; }

    void begin(const chess::Position& start) {
        record_ = GameRecord(start);
        board_ = BoardView();
        board_.flipped = start.sideToMove == Color::Black;
        board_.cursor = board_.flipped ? 52 : 12;
        moves_ = MoveList{};
        result_ = PracticeResult::Ongoing;
        advice_ = helped_ = slipped_ = false;
    }

    // Reprend le dernier coup du joueur, et la réponse s'il y en a une.
    void undo(App& app) {
        if (record_.size() == 0 || result_ == PracticeResult::Success) return app.toast("Aucun coup à annuler");
        board_.cancel();
        record_.undo();
        if (record_.size() % 2 == 1) record_.undo();
        helped_ = true;
        slipped_ = false;
        result_ = PracticeResult::Ongoing;
        turnAt_ = app.now();
        app.audio.play("annule", Quiet);
        board_.show(app, record_);
    }

    void finish(App& app) {
        board_.arrow.reset();
        const bool success = result_ == PracticeResult::Success;
        app.audio.play(success ? "juste" : "faux", 1, 1, 260), app.feel(success ? App::Mood::Happy : App::Mood::Sorry, 260);
        if (!success) return;
        const int played = static_cast<int>(record_.size() + 1) / 2;
        const auto [best, fresh] = app.settings.endgameBest.insert({endgame_.key, helped_ ? 0 : played});
        if (!fresh && !helped_ && (best->second == 0 || played < best->second)) best->second = played;
        app.settings.save();
    }

    const Endgame& endgame_;
    PracticeGoal goal_;
    GameRecord record_;
    LiveReview live_;
    BoardView board_;
    MoveList moves_;
    PracticeResult result_ = PracticeResult::Ongoing;
    Uint32 turnAt_ = 0;
    bool started_ = false, advice_ = false, helped_ = false, slipped_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeEndgamesScreen() { return std::make_unique<EndgamesScreen>(); }
std::unique_ptr<Screen> makeEndgameScreen(const Endgame& endgame) { return std::make_unique<EndgameScreen>(endgame); }
