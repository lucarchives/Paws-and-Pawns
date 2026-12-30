// Leçons : le sommaire, et une leçon illustrée avec ses exercices.
#include "board_view.hpp"
#include "courses.hpp"
#include "hunt.hpp"
#include "rebuttal.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <sstream>

namespace {

using chess::Color;

std::vector<std::string> words(const char* text) {
    std::vector<std::string> result;
    std::istringstream stream(text == nullptr ? "" : text);
    for (std::string word; stream >> word;) result.push_back(word);
    return result;
}

int squareOf(const std::string& name) { return name[0] - 'a' + (name[1] - '1') * 8; }

// Les leçons se suivent d'un thème à l'autre.
const Course* courseAt(int index) {
    for (const CourseGroup& group : courseGroups()) {
        if (index >= 0 && index < static_cast<int>(group.courses.size())) return &group.courses[static_cast<std::size_t>(index)];
        index -= static_cast<int>(group.courses.size());
    }
    return nullptr;
}

int firstOf(int group) {
    int first = 0;
    for (int i = 0; i < group; ++i) first += static_cast<int>(courseGroups()[static_cast<std::size_t>(i)].courses.size());
    return first;
}

int groupOf(int index) {
    int group = 0;
    while (index >= firstOf(group + 1)) ++group;
    return group;
}

int indexOf(const Course& course) {
    int index = 0;
    while (courseAt(index) != &course) ++index;
    return index;
}

class CoursesScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (first_) {  // reprendre à la première leçon qui reste à faire
            first_ = false;
            // Qui a déjà joué n'a pas besoin qu'on lui montre comment vont les pièces.
            for (int i = beginner(app) ? 0 : firstOf(1); courseAt(i) != nullptr; ++i) {
                if (app.settings.coursesDone.count(courseAt(i)->key) > 0) continue;
                group_ = groupOf(i);
                focus_.id = i;
                break;
            }
        }
        if (sort_.update(app, input)) {
            const std::vector<int> shown = list(app);
            if (std::find(shown.begin(), shown.end(), focus_.id) == shown.end()) focus_.id = shown.empty() ? TabId + group_ : shown.front();
            return;
        }
        if (input.action == Action::Back) return app.pop();
        const int groups = static_cast<int>(courseGroups().size());
        if (input.action == Action::L || input.action == Action::R) return open(app, (group_ + (input.action == Action::R ? 1 : groups - 1)) % groups);
        if (input.action == Action::X) return app.push(makeStudiesScreen());
        if (input.action == Action::Y) return app.push(makeFamousGamesScreen());
        if (tall()) sheet_.update(input);
        const int chosen = focus_.update(app, input);
        if (chosen >= TabId) return open(app, chosen - TabId);
        if (const Course* course = courseAt(chosen)) app.push(makeCourseScreen(*course));
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const auto& groups = courseGroups();
        const int total = firstOf(static_cast<int>(groups.size()));
        std::size_t done = 0;
        for (int i = 0; i < total; ++i) done += app.settings.coursesDone.count(courseAt(i)->key);
        if (tall()) return drawTall(app, static_cast<int>(done), total);
        column(app, "chat/lun", {upper(tr(groups[static_cast<std::size_t>(group_)].name)), Jaw::Flat}, say("{0} sur {1}", {plural(done, "leçon", "leçons"), std::to_string(total)}), "");
        for (int i = 0; i < total; ++i) {
            const SDL_Rect cell{46 + i % 15 * 21, 618 + i / 15 * 22, 17, 16};
            app.gfx.fill(cell, app.settings.coursesDone.count(courseAt(i)->key) > 0 ? t.accent : mix(t.cat, inkOn(app, t.cat), 0.18F));
        }

        std::vector<std::string> names;
        for (const auto& group : groups) names.push_back(group.name);
        tabs(app, names, group_, {410, 24, 850, 50}, 38, TabId);
        const std::vector<int> shown = list(app);
        note(app, plural(shown.size(), "leçon", "leçons"), 424, 117, 400);
        SortPanel::tag(app, {974, 90, 280, 50}, t.deep);
        if (shown.empty()) app.gfx.paragraph("Aucune leçon de cette difficulté ici. Appuyez sur − pour en afficher d'autres.", 424, 170, 830, 22, t.onBack);
        if (group_ == 0) drawPieces(app, shown);
        for (std::size_t k = 0; k < shown.size() && group_ != 0; ++k) {
            const Course& course = *courseAt(shown[k]);
            const SDL_Rect rect{424, 152 + static_cast<int>(k) * 128, 830, 118};
            const bool focused = focus_.id == shown[k];
            const SDL_Color ink = choice(app, rect, focused);
            const int right = rect.x + rect.w - 28;
            int taken = difficulty(app, levelOf(course.level), right, rect.y + 58, 50, ink, focused ? t.accent : t.card, true) + 24;
            if (app.settings.coursesDone.count(course.key) > 0) {
                const SDL_FRect mouth{static_cast<float>(right - taken - 84), rect.y + 36.0F, 84, 46};
                app.gfx.mouth(mouth, Jaw::Grin, focused ? t.deep : t.action);
                app.gfx.teeth(upper(tr("Vu")), mouth, Jaw::Grin, ink::Cream, 0.12F, 0.12F, 0.24F);
                taken += 104;
            }
            app.gfx.middle(course.name, rect.x + 28, rect.y + 46, 50, ink, Align::Left, Title, rect.w - 56 - taken);
            app.gfx.middle(course.summary, rect.x + 28, rect.y + 87, 19, ink, Align::Left, Plain, rect.w - 56 - taken);
            app.zone(rect, shown[k]);
        }
        footer(app, {{Action::Confirm, "Commencer"}, {Action::L, "Thème"}, {Action::Minus, "Trier"}, {Action::Y, "Parties célèbres"}, {Action::X, "Lichess"}, {Action::Back, "Retour"}}, 424);
        sort_.draw(app);
    }

private:
    static constexpr int TabId = 300;

    void drawTall(App& app, int done, int total) {
        const Theme& t = app.theme();
        const auto& groups = courseGroups();
        title(app, "Leçons", 0, 300);
        SortPanel::tag(app, cornerTag(), t.deep);
        band.under = 34;
        column(app, "chat/lun", {upper(tr(groups[static_cast<std::size_t>(group_)].name)), Jaw::Flat}, say("{0} sur {1}", {plural(static_cast<std::size_t>(done), "leçon", "leçons"), std::to_string(total)}), "");
        gauge(app, {band.left, band.low + 12, ScreenWidth - 16 - band.left, 16}, done / static_cast<float>(std::max(1, total)), t.deep, mix(t.back, {0, 0, 0, 255}, 0.18F));
        std::vector<std::string> names;
        for (const auto& group : groups) names.push_back(group.name);
        tabs(app, names, group_, {}, 38, TabId);
        const std::vector<int> shown = list(app);
        int y = sheet_.begin(app, SafeBottom + 76);
        if (shown.empty()) y += app.gfx.paragraph("Aucune leçon de cette difficulté ici.", 16, y + 10, 528, 22, t.onBack) + 10;
        static constexpr chess::PieceType pieces[] = {chess::PieceType::Rook, chess::PieceType::Bishop, chess::PieceType::Queen, chess::PieceType::King, chess::PieceType::Knight, chess::PieceType::Pawn};
        for (std::size_t k = 0; k < shown.size(); ++k) {
            const Course& course = *courseAt(shown[k]);
            // Une seule ligne d'explication : une carte plus basse.
            const int high = group_ == 0 ? 122 : 78 + app.gfx.paragraphHeight(course.summary, 490, 19);
            const SDL_Rect rect{16, y, 528, high};
            const SDL_Color ink = tile(app, rect, t.card);
            const int left = group_ == 0 ? rect.x + 140 : rect.x + 20, right = rect.x + rect.w - 18;
            if (group_ == 0) {
                const SDL_Rect face{rect.x, rect.y, 122, rect.h};
                app.gfx.fill(face, k % 2 == 0 ? app.gfx.darkSquare() : app.gfx.lightSquare());
                app.gfx.piece({pieces[shown[k]], Color::White}, {face.x + 6, face.y + 6, 110, 110});
            }
            int taken = group_ == 0 ? 0 : difficulty(app, levelOf(course.level), right, rect.y + 34, 34, ink, t.card) + 14;
            if (app.settings.coursesDone.count(course.key) > 0) medal(app, "meilleur", {right - taken - 32, rect.y + 18, 32, 32}), taken += 44;
            app.gfx.middle(course.name, left, rect.y + 34, 40, ink, Align::Left, Title, right - left - taken);
            app.gfx.paragraph(course.summary, left, rect.y + 60, right - left, 19, ink, 54);
            app.zone(rect, shown[k]);
            y += high + 8;
        }
        sheet_.end(app, y);
        footer(app, {{Action::Y, "Parties célèbres"}, {Action::X, "Lichess"}, {Action::Back, "Retour"}});
        sort_.draw(app);
    }
    Sheet sheet_;

    // Une tuile par pièce, dessinée en grand.
    void drawPieces(App& app, const std::vector<int>& shown) const {
        static constexpr chess::PieceType pieces[] = {chess::PieceType::Rook, chess::PieceType::Bishop, chess::PieceType::Queen, chess::PieceType::King, chess::PieceType::Knight, chess::PieceType::Pawn};
        for (std::size_t k = 0; k < shown.size(); ++k) {
            const Course& course = *courseAt(shown[k]);
            const SDL_Rect rect{424 + static_cast<int>(k % 2) * 420, 152 + static_cast<int>(k / 2) * 170, 410, 160};
            const SDL_Rect face{rect.x, rect.y, 150, rect.h};
            const SDL_Color ink = choice(app, rect, shown[k] == focus_.id, (k / 2 + k) % 2 == 1);
            app.gfx.fill(face, (k / 2 + k) % 2 == 0 ? app.gfx.darkSquare() : app.gfx.lightSquare());
            app.gfx.piece({pieces[shown[k]], Color::White}, {face.x + 7, face.y + 12, 136, 136});
            const bool done = app.settings.coursesDone.count(course.key) > 0;
            app.gfx.middle(course.name, rect.x + 170, rect.y + 46, 46, ink, Align::Left, Title, done ? 190 : 226);
            if (done) medal(app, "meilleur", {rect.x + rect.w - 44, rect.y + 30, 32, 32});
            app.gfx.paragraph(course.summary, rect.x + 170, rect.y + 78, 226, 18, ink, 72);
            app.zone(rect, shown[k]);
        }
    }

    static bool beginner(const App& app) {
        return app.settings.puzzlesSolved + app.settings.puzzlesFailed < 10 && app.history.games().size() < 3;
    }

    std::vector<int> list(const App& app) const {
        std::vector<int> items;
        for (int i = firstOf(group_); i < firstOf(group_ + 1); ++i) items.push_back(i);
        return SortPanel::order(app, items, [](int i) { return levelOf(courseAt(i)->level); });
    }

    void open(App& app, int group) {
        group_ = group;
        const std::vector<int> shown = list(app);
        focus_.id = shown.empty() ? TabId + group : shown.front();
    }

    int group_ = 0;
    SortPanel sort_;
    Focus focus_;
    bool first_ = true;
};

class CourseScreen : public Screen {
public:
    explicit CourseScreen(const Course& course) : course_(course), solved_(course.steps.size(), false) { open(0); }

    const GameRecord* record() const override { return &record_; }

    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) {
            if (input.direct || !board_.cancel()) app.leave("Quitter la leçon ?");
            return;
        }
        if (input.action == Action::L && step_ > 0) return open(step_ - 1);
        if (input.action == Action::R && step_ + 1 < course_.steps.size()) return open(step_ + 1);
        if (input.action == Action::Y && hunting()) return open(step_);
        if (input.action == Action::Y) board_.flipped = !board_.flipped;
        const bool touched = input.tapped && app.hit(input.x, input.y) == NextZone;
        if (finished()) {
            if (touched || input.action == Action::Confirm) return next(app);
        } else if (hunting()) {
            return hunt(app, input);
        } else {
            if (rebuttal_.active() && !rebuttal_.update(app, board_, record_, input)) return;
            if (input.action == Action::X) help(app);
            exercise(app, input);
            if (rebuttal_.active()) return;
        }
        board_.show(app, record_);
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const CourseStep& step = course_.steps[step_];
        const bool exercise = step.success != nullptr;
        if (tall()) {  // l'échiquier ne bouge pas d'une étape à l'autre : la plus longue décide
            if (longest_ == 0) for (const CourseStep& one : course_.steps) longest_ = std::max(longest_, app.gfx.paragraphHeight(one.text, PanelWidth, 20));
            share(std::max(268, longest_ + 182));
        }
        board_.draw(app, !finished());
        const char* const word = !exercise ? "À retenir" : finished() ? "Bravo !" : wrong_ ? "Non !" : played_ > 0 ? "Bien vu !" : "À vous";
        const SDL_Color ground = exercise && finished() ? t.accent : wrong_ ? ink::Red : ink::Pink;
        stage(app, sceneOf(236), ground, exercise && finished() ? "court/jol-rouge" : wrong_ ? "court/eff" : ground.r == ink::Pink.r && ground.g == ink::Pink.g ? "court/lun-rouge" : "court/lun",
              upper(tr(word)), !exercise ? Jaw::Flat : wrong_ ? Jaw::Pout : Jaw::Grin);

        below(app, 236);
        const SDL_Color ink = panel(app, 236);
        const bool packed = tight(236);
        if (!packed) {
            const int middle = tall() ? 262 : 270, cats = difficulty(app, levelOf(course_.level), PanelRight, middle, 34, ink, t.deep);
            app.gfx.middle(course_.name, PanelLeft, middle + 2, tall() ? 38 : 44, ink, Align::Left, Title, PanelWidth - cats - 20);
        }
        const int total = static_cast<int>(course_.steps.size());
        const int bar = packed ? 246 : tall() ? 288 : 300;
        progress(app, {PanelLeft, bar, PanelWidth, 8}, static_cast<int>(step_) + 1, total, t.accent, t.raised);
        const bool won = finished() && exercise;
        // Pourquoi c'est faux tient sur deux ou trois lignes : l'encadré du bas monte d'autant.
        const std::string why = rebuttal_.active() ? rebuttal_.text() : std::string{};
        const int taller = why.empty() ? 0 : std::max(0, app.gfx.paragraphHeight(why, PanelWidth - 40, 17) + 48 - 68);
        const int room = tall() ? KeysTop - 84 - taller - bar - 20 - (hunting() ? 58 : 0) : won ? 138 : 216 - taller;
        if (!tall() || !won) app.gfx.paragraph(step.text, PanelLeft, bar + (tall() ? 18 : 24), PanelWidth, 20, ink, room);
        if (hunting()) drawHunt(app);
        if (won) app.gfx.paragraph(step.success, PanelLeft, tall() ? bar + 18 : 474, PanelWidth, tall() ? 20 : 18, t.accent, tall() ? room : 72);
        const SDL_Rect go{PanelLeft, KeysTop - (tall() ? 76 : 80) - taller, PanelWidth, 68 + taller};
        if (finished()) {
            const SDL_Color verb = tile(app, go, t.accent);
            app.gfx.middle(static_cast<int>(step_) + 1 == total ? "Terminer la leçon" : "Continuer", go.x + 24, go.y + 34, 42, verb, Align::Left, Title, go.w - 100);
            key(app, "A", go.x + go.w - 42, go.y + 34, 20, t.deep, t.onDeep);
            app.zone(go, NextZone);
        } else {
            const SDL_Color verb = tile(app, go, wrong_ ? ink::Red : t.raised);
            const std::string first = hunting() ? tr(wrong_ ? "Une souris s'échappe" : "Attrapez les souris") : rebuttal_.active() ? rebuttal_.headline(app) : std::string{};
            const std::string second = hunting() ? wrong_ ? tr("Ce pion ne peut plus la prendre. Y pour recommencer.") : caught_ == 0 ? say("Il suffit de {0}.", {plural(static_cast<std::size_t>(par_), "coup", "coups")}) : say("{0}, {1} suffisent", {plural(static_cast<std::size_t>(caught_), "coup", "coups"), std::to_string(par_)}) : std::string{};
            app.gfx.middle(!first.empty() ? first : wrong_ ? "Pas tout à fait" : record_.at(0).sideToMove == Color::White ? "Les Blancs jouent" : "Les Noirs jouent", go.x + 20, go.y + 23, 28, verb, Align::Left, Title, go.w - 40);
            if (!why.empty()) app.gfx.paragraph(why, go.x + 20, go.y + 40, go.w - 40, 17, verb);
            else app.gfx.middle(!second.empty() ? second : wrong_ ? "Ce n'est pas l'idée de la leçon. Réessayez, ou demandez un indice." : played_ > 0 ? "Très bien. Continuez !" : "Trouvez le coup sur l'échiquier.",
                           go.x + 20, go.y + 51, 17, verb, Align::Left, Plain, go.w - 40);
        }
        std::vector<Hint> commands{{Action::L, "Précédent"}, {Action::R, "Suivant"}, {Action::Y, hunting() ? "Rejouer" : "Retourner"}, {Action::Back, "Quitter"}};
        if (rebuttal_.active()) commands = {{Action::Confirm, "Réessayer"}, {Action::X, "Indice"}, {Action::Back, "Quitter"}};
        else if (finished()) { if (!tall()) commands.insert(commands.begin(), {Action::Confirm, "Continuer"}); }
        else commands.insert(commands.begin(), {Action::X, board_.hint >= 0 ? "Montrer" : "Indice"});
        keys(app, commands, (finished() && !tall()) || rebuttal_.active());
    }

private:
    int longest_ = 0;
    static constexpr int NextZone = 700;

    // Le jeu des souris, où l'on joue seul.
    bool hunting() const { return course_.steps[step_].hunt != nullptr && course_.steps[step_].success != nullptr; }
    bool finished() const { return hunting() ? miceLeft(record_.last()) == 0 && record_.size() == 0 : played_ == line_.size(); }

    void open(std::size_t step) {
        step_ = step;
        const CourseStep& now = course_.steps[step];
        rebuttal_.close();
        record_ = GameRecord(now.hunt != nullptr ? huntStart(now.hunt) : now.fen == nullptr ? chess::initialPosition() : chess::positionFromFen(now.fen));
        caught_ = 0;
        mice_ = miceLeft(record_.last());
        par_ = hunting() ? solveHunt(record_.last()).value_or(HuntPlan{}).moves : 0;
        line_ = words(now.solution);
        played_ = 0;
        wrong_ = false;
        board_ = BoardView();
        board_.flipped = now.solution != nullptr && record_.last().sideToMove == Color::Black;
        board_.cursor = board_.flipped ? 52 : 12;
        board_.dots = true;
        board_.mice = now.hunt != nullptr;
        if (board_.mice) {
            for (int square = 0; square < 64; ++square) {
                const chess::Piece piece = record_.last().squares[static_cast<std::size_t>(square)];
                if (piece.type != chess::PieceType::Empty && piece.color == Color::White) board_.cursor = square;
            }
        }
        for (const std::string& square : words(now.squares)) board_.marked.push_back(squareOf(square));
        for (const std::string& arrow : words(now.arrows)) {
            board_.arrows.push_back({squareOf(arrow), squareOf(arrow.substr(2)), chess::PieceType::Empty});
        }
    }

    void hunt(App& app, const Input& input) {
        // Le coup posé, c'est encore aux Blancs : les souris ne jouent pas.
        if (record_.size() > 0) {
            board_.show(app, record_);
            if (board_.animating(app)) return;
            record_ = GameRecord(passed(record_.last()));
            board_.show(app, record_);
            if (miceLeft(record_.last()) == 0) {
                solved_[step_] = true;
                app.audio.play("juste", 1, 1, 60), app.feel(App::Mood::Happy, 60);
            } else if (!solveHunt(record_.last())) {
                wrong_ = true;
                app.audio.play("faux"), app.feel(App::Mood::Sorry);
            }
            return;
        }
        if (input.action == Action::X && !wrong_) {
            if (const auto plan = solveHunt(record_.last())) board_.arrow = plan->first;
            app.audio.play("indice");
        }
        if (const auto move = board_.update(app, input, !wrong_)) {
            record_.play(*move);
            ++caught_;
            board_.arrow.reset();
        }
        board_.show(app, record_);
    }

    // Les souris du plateau, celles déjà prises effacées, et le score à la fin.
    void drawHunt(App& app) const {
        const int left = miceLeft(record_.last());
        // Chacune sur sa case : une souris noire ne se verrait pas sur le panneau.
        for (int i = 0; i < mice_; ++i) {
            const SDL_Rect cell{PanelLeft + i * 54, KeysTop - 218 + (tall() ? 80 : 0), 54, 54};
            const bool caught = i < mice_ - left;
            app.gfx.fill(cell, withAlpha(i % 2 == 0 ? app.gfx.lightSquare() : app.gfx.darkSquare(), caught ? 60 : 255));
            app.gfx.draw("souris/bp", static_cast<float>(cell.x), static_cast<float>(cell.y), 0.054F, caught ? 90 : 255);
        }
        if (!finished()) return;
        const std::string score = caught_ <= par_ ? say("{0}, parfait !", {plural(static_cast<std::size_t>(caught_), "coup", "coups")})
                                                  : say("{0}, {1} suffisent", {plural(static_cast<std::size_t>(caught_), "coup", "coups"), std::to_string(par_)});
        app.gfx.middle(score, PanelRight, KeysTop - 191 + (tall() ? 80 : 0), 18, app.theme().onDeep, Align::Right, Bold, PanelWidth - mice_ * 54 - 12);
    }

    // Coups acceptés à ce point de la ligne ; le premier est celui de la leçon.
    std::vector<chess::Move> expected() const {
        std::vector<chess::Move> moves;
        std::istringstream choices(line_[played_]);
        for (std::string san; std::getline(choices, san, '|');) {
            if (const auto move = chess::parseSan(record_.last(), san)) moves.push_back(*move);
        }
        return moves;
    }

    void help(App& app) {
        if (played_ % 2 == 1) return;
        const chess::Move move = expected().front();
        // La pièce d'abord ; le coup, seulement si on le redemande après l'avoir cherchée.
        if (board_.hint >= 0) {
            if (board_.arrow || app.now() - hintAt_ < 1200) return;
            board_.arrow = move;
        }
        board_.hint = move.from;
        hintAt_ = app.now();
        app.audio.play("indice");
    }

    void play(App& app, const chess::Move& move) {
        record_.play(move);
        ++played_;
        turnAt_ = app.now();
        board_.arrow.reset();
        board_.arrows.clear();
        board_.marked.clear();
        board_.wrong = -1;
        wrong_ = false;
        if (!finished()) return;
        solved_[step_] = true;
        app.audio.play("juste", 1, 1, 260), app.feel(App::Mood::Happy, 260);
    }

    void exercise(App& app, const Input& input) {
        if (played_ % 2 == 1) {
            if (app.now() - turnAt_ > 650) play(app, expected().front());
            return;
        }
        const auto move = board_.update(app, input, true);
        if (!move) return;
        const std::vector<chess::Move> good = expected();
        if (std::find(good.begin(), good.end(), *move) != good.end()) return play(app, *move);
        // Un autre mat vaut toujours la solution.
        GameRecord other(record_.last());
        other.play(*move);
        if (other.status().reason == chess::EndReason::Checkmate) {
            line_.resize(played_ + 1);
            return play(app, *move);
        }
        wrong_ = true;
        app.audio.play("faux"), app.feel(App::Mood::Sorry);
        rebuttal_.open(app, board_, record_.last(), *move);
    }

    void next(App& app) {
        if (step_ + 1 < course_.steps.size()) return open(step_ + 1);
        for (std::size_t i = 0; i < solved_.size(); ++i) {
            if (course_.steps[i].success == nullptr || solved_[i]) continue;
            app.toast("Il reste un exercice à réussir");
            return open(i);
        }
        app.settings.coursesDone.insert(course_.key);
        app.settings.save();
        app.audio.play("niveau", 1, 1, 150);
        if (onDone) return app.completed();
        const Course* following = courseAt(indexOf(course_) + 1);
        if (following == nullptr) {
            app.toast("Leçon terminée. C'était la dernière !");
            return app.pop();
        }
        app.ask("Leçon terminée", say("Leçon suivante : {0}.", {following->name}), {"Continuer", "Sommaire"},
                [&app, following](int choice) {
                    if (choice == 0) app.replace(makeCourseScreen(*following));
                    else app.pop();
                });
    }

    const Course& course_;
    std::vector<bool> solved_;
    std::size_t step_ = 0, played_ = 0;
    GameRecord record_;
    std::vector<std::string> line_;
    BoardView board_;
    Rebuttal rebuttal_;
    int mice_ = 0, caught_ = 0, par_ = 0;  // souris au départ ; coups joués, et le minimum
    Uint32 turnAt_ = 0, hintAt_ = 0;
    bool wrong_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeCoursesScreen() { return std::make_unique<CoursesScreen>(); }
std::unique_ptr<Screen> makeCourseScreen(const Course& course) { return std::make_unique<CourseScreen>(course); }
