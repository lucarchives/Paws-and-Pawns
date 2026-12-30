// La séance du jour : trois ou quatre exercices, choisis selon ce qui reste à revoir et à découvrir.
#include "courses.hpp"
#include "endgames.hpp"
#include "puzzle_path.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>

namespace {

class DailyScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        app.daily.plan(app, today());
        if (focus_.id < 0) focus_.id = next(app);
        if (input.action == Action::Back) return app.pop();
        const int chosen = focus_.update(app, input);
        if (input.action == Action::Plus || chosen == StartId) {
            if (const int step = next(app); step != StartId) launch(app, static_cast<Daily::Step>(step));
            else app.toast("Séance terminée, à demain !");
        } else if (chosen >= 0) {
            if (app.daily.done[static_cast<std::size_t>(chosen)]) app.toast("Déjà fait aujourd'hui");
            else launch(app, static_cast<Daily::Step>(chosen));
        }
    }

    void resumed(App& app) override {
        focus_.id = next(app);
        if (app.daily.finished() && !cheered_) {
            cheered_ = true;
            app.audio.play("victoire", 1, 1, 300);
        }
    }

    void draw(App& app) override {
        app.daily.plan(app, today());
        const Theme& t = app.theme();
        const Daily& daily = app.daily;
        const bool over = daily.finished();
        const int streak = daily.streak(today());
        if (tall()) title(app, "Séance du jour"), band.wanted = static_cast<int>(daily.steps.size()) * 132 + 74, band.under = 54;
        column(app, over ? "chat/joi" : "chat/vus", {over ? upper(tr("Bravo !")) : say("{0} MIN", {std::to_string(daily.minutes())}), Jaw::Grin}, over ? tr("Séance terminée") : tall() ? say("{0} petites étapes", {std::to_string(daily.steps.size())}) : tr("Séance du jour"),
               streak > 1 ? say("{0} jours de suite", {std::to_string(streak)}) : streak == 1 && over ? tr("Revenez demain pour continuer.") : tr("Un peu chaque jour, et ça rentre."));
        // Les sept derniers jours, cochés s'ils ont eu leur séance ; aujourd'hui à droite.
        const std::vector<std::string> initials = split(tr("LMMJVSD"));
        for (int i = 0; i < Daily::Week; ++i) {
            const int day = today() - Daily::Week + 1 + i;
            const bool done = std::find(daily.days.begin(), daily.days.end(), day) != daily.days.end();
            const SDL_Color ink = inkOn(app, t.cat);
            const SDL_Rect box = tall() ? SDL_Rect{band.left + i * ((ScreenWidth - 10 - band.left) / 7), band.low + 16, (ScreenWidth - 10 - band.left) / 7 - 6, 38} : SDL_Rect{62 + i * 40, 672, 34, 34};
            if (!tall()) app.gfx.middle(initials[static_cast<std::size_t>(day + 3) % initials.size()], box.x + 17, 658, 15, ink, Align::Center, Bold, 34);  // le jour 0 est un jeudi
            app.gfx.fill(box, done ? t.accent : tall() ? t.card : mix(t.cat, ink, 0.18F));
            if (tall() && !done) app.gfx.middle(initials[static_cast<std::size_t>(day + 3) % initials.size()], box.x + box.w / 2, box.y + 19, 17, inkOn(app, t.card), Align::Center, Bold, 34);
            if (!done) continue;
            app.gfx.line(box.x + 9.0F, box.y + 17.0F, box.x + 15.0F, box.y + 24.0F, 4, t.onAccent);
            app.gfx.line(box.x + 15.0F, box.y + 24.0F, box.x + 26.0F, box.y + 10.0F, 4, t.onAccent);
        }

        const int count = static_cast<int>(daily.steps.size()), step_ = tall() ? std::min(168, (bottomButtonTop() - 8 - Content.y) / std::max(1, count)) : 128;
        for (int i = 0; i < count; ++i) {
            const Daily::Step step = daily.steps[static_cast<std::size_t>(i)];
            const SDL_Rect rect = tall() ? SDL_Rect{16, Content.y + i * step_, 528, step_ - 8} : SDL_Rect{424, 24 + i * 128, 830, 118};
            const bool focused = focus_.id == step, done = daily.done[step];
            const SDL_Color ink = done && !focused ? tile(app, rect, restOf(t)) : choice(app, rect, focused);
            const int middle = rect.y + rect.h / 2, room = rect.w - 140;
            if (done) medal(app, "meilleur", {rect.x + 28, middle - 24, 48, 48});
            else key(app, std::to_string(i + 1), rect.x + 52, middle, 24, focused ? t.deep : t.accent, focused ? t.onDeep : t.onAccent);
            const auto [name, detail] = describe(app, step);
            app.gfx.middle(name, rect.x + 100, middle - (tall() ? 24 : 13), tall() ? 40 : 48, ink, Align::Left, Title, room);
            if (tall()) app.gfx.paragraph(detail, rect.x + 100, middle + 2, room, 19, ink, 52);
            else app.gfx.middle(detail, rect.x + 100, rect.y + 87, 19, ink, Align::Left, Plain, room);
            app.zone(rect, step);
        }
        if (tall()) {
            const bool started = std::any_of(daily.steps.begin(), daily.steps.end(), [&](Daily::Step step) { return daily.done[step]; });
            bottomButton(app, over ? "À demain !" : started ? "Continuer" : "Commencer", StartId);
            backButton(app);
            return;
        }
        const SDL_Rect go{424, 24 + count * 128, 830, 632 - count * 128};
        const SDL_Color verb = tile(app, go, over ? t.raisedToo : focus_.id == StartId ? t.accent : t.deep);
        const bool begun = std::any_of(daily.steps.begin(), daily.steps.end(), [&](Daily::Step step) { return daily.done[step]; });
        app.gfx.middle(over ? "À demain !" : begun ? "Continuer" : "Commencer", go.x + 32, go.y + go.h / 2, 70, verb, Align::Left, Title, 680);
        if (!over) key(app, "+", go.x + go.w - 62, go.y + go.h / 2, 26, focus_.id == StartId ? t.deep : t.accent, focus_.id == StartId ? t.onDeep : t.onAccent);
        app.zone(go, StartId);
        std::vector<Hint> commands{{Action::Back, "Retour"}};
        if (!over) commands.insert(commands.begin(), {{Action::Plus, begun ? "Continuer" : "Commencer"}, {Action::Confirm, "Choisir"}});
        footer(app, commands, 424);
    }

private:
    static constexpr int StartId = 100;

    static int next(const App& app) {
        for (const Daily::Step step : app.daily.steps) if (!app.daily.done[step]) return step;
        return StartId;
    }

    static std::pair<std::string, std::string> describe(const App& app, Daily::Step step) {
        const Daily& daily = app.daily;
        switch (step) {
            case Daily::Mistakes:
                return {tr("Vos erreurs"), say("{0} de vos parties, à rejouer", {plural(static_cast<std::size_t>(daily.mistakes), "position", "positions")})};
            case Daily::Opening:
                return {tr(daily.opening), tr(daily.recital ? "Une ouverture à réciter de mémoire" : "Une ouverture à découvrir, puis à réciter")};
            case Daily::Puzzles: {
                const std::size_t due = std::min<std::size_t>(3, app.revisions.duePuzzles(today()).size());
                return {say("{0} problèmes", {std::to_string(Daily::PuzzlesAsked)}),
                        !daily.done[step] && due > 0 ? say("Dont {0} que vous aviez ratés", {std::to_string(due)}) : tr(weakThemes(app.settings).empty() ? "À votre niveau" : "Vos points faibles d'abord")};
            }
            case Daily::Lesson:
                if (const Course* course = courseNamed(daily.course)) return {tr(course->name), say("Leçon : {0}", {tr(course->summary)})};
                break;
            case Daily::Endgame:
                if (const Endgame* endgame = endgameNamed(daily.endgame)) return {tr(endgame->name), tr("Une finale à conclure contre Stockfish")};
                break;
            default: break;
        }
        return {};
    }

    // Les ratés d'abord, puis des nouveaux, un sur deux dans un thème à travailler.
    static std::vector<Puzzle> puzzles(App& app) {
        std::vector<Puzzle> queue;
        for (const std::string& id : app.revisions.duePuzzles(today())) {
            Puzzle puzzle;
            if (queue.size() < 3 && app.puzzles.find(id, puzzle)) queue.push_back(puzzle);
        }
        std::unordered_set<std::string> seen = app.settings.solvedIds;
        const std::vector<std::string> weak = weakThemes(app.settings);
        while (static_cast<int>(queue.size()) < Daily::PuzzlesAsked) {
            Puzzle puzzle;
            const std::string theme = !weak.empty() && queue.size() % 2 == 1 ? weak[app.random() % std::min<std::size_t>(3, weak.size())] : std::string{};
            if (!app.puzzles.pick(theme, app.settings.puzzleRating, seen, app.random, puzzle)) break;
            seen.insert(puzzle.id);
            queue.push_back(puzzle);
        }
        return queue;
    }

    void launch(App& app, Daily::Step step) {
        std::unique_ptr<Screen> screen;
        switch (step) {
            case Daily::Mistakes: {
                std::vector<std::string> due = app.revisions.dueMistakes(today());
                due.resize(std::min(due.size(), static_cast<std::size_t>(app.daily.mistakes)));
                if (!due.empty()) screen = makeMistakesReview(std::move(due));
                break;
            }
            case Daily::Opening:
                if (const Lesson* lesson = lessonNamed(app.daily.opening)) screen = app.daily.recital ? makeLessonScreen(*lesson, true) : makeGuideScreen(*lesson);
                break;
            case Daily::Puzzles: screen = makeSessionPuzzlesScreen(puzzles(app)); break;
            case Daily::Lesson: if (const Course* course = courseNamed(app.daily.course)) screen = makeCourseScreen(*course); break;
            case Daily::Endgame: if (const Endgame* endgame = endgameNamed(app.daily.endgame)) screen = makeEndgameScreen(*endgame); break;
            default: break;
        }
        // Déjà revue ailleurs dans la journée : l'étape est faite.
        if (!screen) {
            app.daily.complete(step);
            focus_.id = next(app);
            return;
        }
        screen->onDone = [&app, step] { app.daily.complete(step); };
        app.push(std::move(screen));
    }

    Focus focus_{-1};
    bool cheered_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeDailyScreen() { return std::make_unique<DailyScreen>(); }
