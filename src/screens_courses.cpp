// Leçons : le sommaire, et une leçon illustrée avec ses exercices.
#include "board_view.hpp"
#include "courses.hpp"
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

const Course* courseAt(int index) {
    const auto& groups = courseGroups();
    const int group = index / CoursesPerGroup;
    return index < 0 || group >= static_cast<int>(groups.size()) ? nullptr : &groups[group].courses[index % CoursesPerGroup];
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
            for (int i = 0; courseAt(i) != nullptr; ++i) {
                if (app.settings.coursesDone.count(courseAt(i)->key) > 0) continue;
                group_ = i / CoursesPerGroup;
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
        const int chosen = focus_.update(app, input);
        if (chosen >= TabId) return open(app, chosen - TabId);
        if (const Course* course = courseAt(chosen)) app.push(makeCourseScreen(*course));
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const auto& groups = courseGroups();
        const int total = static_cast<int>(groups.size()) * CoursesPerGroup;
        std::size_t done = 0;
        for (int i = 0; i < total; ++i) done += app.settings.coursesDone.count(courseAt(i)->key);
        column(app, "chat/lun", {upper(tr(groups[static_cast<std::size_t>(group_)].name)), Jaw::Flat}, say("{0} sur {1}", {plural(done, "leçon", "leçons"), std::to_string(total)}), "");
        for (int i = 0; i < total; ++i) {
            const SDL_Rect cell{46 + i % 12 * 26, 616 + i / 12 * 22, 21, 16};
            app.gfx.fill(cell, app.settings.coursesDone.count(courseAt(i)->key) > 0 ? t.accent : mix(t.cat, inkOn(app, t.cat), 0.18F));
        }

        std::vector<std::string> names;
        for (const auto& group : groups) names.push_back(group.name);
        tabs(app, names, group_, {410, 24, 850, 50}, 38, TabId);
        const std::vector<int> shown = list(app);
        note(app, plural(shown.size(), "leçon", "leçons"), 424, 117, 400);
        SortPanel::tag(app, {974, 90, 280, 50}, t.deep);
        if (shown.empty()) app.gfx.paragraph("Aucune leçon de cette difficulté ici. Appuyez sur − pour en afficher d'autres.", 424, 170, 830, 22, t.onBack);
        for (std::size_t k = 0; k < shown.size(); ++k) {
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

    std::vector<int> list(const App& app) const {
        std::vector<int> items;
        for (int i = 0; i < CoursesPerGroup; ++i) items.push_back(group_ * CoursesPerGroup + i);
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
            if (!board_.cancel()) app.pop();
            return;
        }
        if (input.action == Action::L && step_ > 0) return open(step_ - 1);
        if (input.action == Action::R && step_ + 1 < course_.steps.size()) return open(step_ + 1);
        if (input.action == Action::Y) board_.flipped = !board_.flipped;
        const bool touched = input.tapped && app.hit(input.x, input.y) == NextZone;
        if (finished()) {
            if (touched || input.action == Action::Confirm) return next(app);
        } else {
            if (input.action == Action::X) help(app);
            exercise(app, input);
        }
        board_.show(app, record_);
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const CourseStep& step = course_.steps[step_];
        const bool exercise = step.solution != nullptr;
        board_.draw(app, !finished());
        const char* const word = !exercise ? "À retenir" : finished() ? "Bravo !" : wrong_ ? "Non !" : played_ > 0 ? "Bien vu !" : "À vous";
        const SDL_Color ground = exercise && finished() ? t.accent : wrong_ ? ink::Red : ink::Pink;
        stage(app, {SidePanel.x, 0, SidePanel.w, 236}, ground, exercise && finished() ? "court/jol-rouge" : wrong_ ? "court/eff" : ground.r == ink::Pink.r && ground.g == ink::Pink.g ? "court/lun-rouge" : "court/lun",
              upper(tr(word)), !exercise ? Jaw::Flat : wrong_ ? Jaw::Pout : Jaw::Grin);

        const SDL_Color ink = panel(app, 236);
        const int cats = difficulty(app, levelOf(course_.level), PanelRight, 270, 34, ink, t.deep);
        app.gfx.middle(course_.name, PanelLeft, 272, 44, ink, Align::Left, Title, PanelWidth - cats - 20);
        const int total = static_cast<int>(course_.steps.size());
        progress(app, {PanelLeft, 300, PanelWidth, 8}, static_cast<int>(step_) + 1, total, t.accent, t.raised);
        const int room = finished() && exercise ? 138 : 216;
        app.gfx.paragraph(step.text, PanelLeft, 324, PanelWidth, 20, ink, room);
        if (exercise && finished()) app.gfx.paragraph(step.success, PanelLeft, 474, PanelWidth, 18, t.accent, 72);
        const SDL_Rect go{PanelLeft, 552, PanelWidth, 68};
        if (finished()) {
            const SDL_Color verb = tile(app, go, t.accent);
            app.gfx.middle(static_cast<int>(step_) + 1 == total ? "Terminer la leçon" : "Continuer", go.x + 24, go.y + 34, 42, verb, Align::Left, Title, go.w - 100);
            key(app, "A", go.x + go.w - 42, go.y + 34, 20, t.deep, t.onDeep);
            app.zone(go, NextZone);
        } else {
            const SDL_Color verb = tile(app, go, wrong_ ? ink::Red : t.raised);
            app.gfx.middle(wrong_ ? "Pas tout à fait" : record_.at(0).sideToMove == Color::White ? "Les Blancs jouent" : "Les Noirs jouent", go.x + 20, go.y + 23, 28, verb, Align::Left, Title, go.w - 40);
            app.gfx.middle(wrong_ ? "Ce n'est pas l'idée de la leçon. Réessayez, ou demandez un indice." : played_ > 0 ? "Très bien. Continuez !" : "Trouvez le coup sur l'échiquier.",
                           go.x + 20, go.y + 51, 17, verb, Align::Left, Plain, go.w - 40);
        }
        std::vector<Hint> commands{{Action::L, "Précédent"}, {Action::R, "Suivant"}, {Action::Y, "Retourner"}, {Action::Back, "Quitter"}};
        if (finished()) commands.insert(commands.begin(), {Action::Confirm, "Continuer"});
        else commands.insert(commands.begin(), {Action::X, board_.hint >= 0 ? "Montrer" : "Indice"});
        keys(app, commands, finished());
    }

private:
    static constexpr int NextZone = 700;

    bool finished() const { return played_ == line_.size(); }

    void open(std::size_t step) {
        step_ = step;
        const CourseStep& now = course_.steps[step];
        record_ = GameRecord(now.fen == nullptr ? chess::initialPosition() : chess::positionFromFen(now.fen));
        line_ = words(now.solution);
        played_ = 0;
        wrong_ = false;
        board_ = BoardView();
        board_.flipped = now.solution != nullptr && record_.last().sideToMove == Color::Black;
        board_.cursor = board_.flipped ? 52 : 12;
        board_.dots = true;
        for (const std::string& square : words(now.squares)) board_.marked.push_back(squareOf(square));
        for (const std::string& arrow : words(now.arrows)) {
            board_.arrows.push_back({squareOf(arrow), squareOf(arrow.substr(2)), chess::PieceType::Empty});
        }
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
        if (board_.hint >= 0) board_.arrow = move;
        board_.hint = move.from;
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
        app.audio.play("juste", 1, 1, 260);
    }

    void exercise(App& app, const Input& input) {
        if (board_.wrong >= 0 && app.now() - turnAt_ > 700) board_.wrong = -1;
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
        turnAt_ = app.now();
        board_.reject(move->to);
        app.audio.play("faux");
    }

    void next(App& app) {
        if (step_ + 1 < course_.steps.size()) return open(step_ + 1);
        for (std::size_t i = 0; i < solved_.size(); ++i) {
            if (course_.steps[i].solution == nullptr || solved_[i]) continue;
            app.toast("Il reste un exercice à réussir");
            return open(i);
        }
        app.settings.coursesDone.insert(course_.key);
        app.settings.save();
        app.audio.play("niveau", 1, 1, 150);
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
    Uint32 turnAt_ = 0;
    bool wrong_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeCoursesScreen() { return std::make_unique<CoursesScreen>(); }
std::unique_ptr<Screen> makeCourseScreen(const Course& course) { return std::make_unique<CourseScreen>(course); }
