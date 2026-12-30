// Compétences gagnées en jouant, succès dans toute l'application, et thèmes à travailler d'après les problèmes.
#include "bots.hpp"
#include "openings.hpp"
#include "puzzle_path.hpp"
#include "puzzles.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cmath>

namespace {

bool odd(int id) { return (id / 3 + id % 3) % 2 == 1; }

// Une case de la grille : son fond, son nom, et la place du dessin à gauche.
struct Cell { SDL_Rect rect; SDL_Color ground, ink, full; };
int sheetTop = 0;  // à la verticale, la grille défile
Cell cell(App& app, int id, const char* name, int level, bool focused) {
    const Theme& t = app.theme();
    const SDL_Rect rect = tall() ? SDL_Rect{16 + id % 2 * 267, sheetTop + id / 2 * 142, 261, 134} : SDL_Rect{424 + id % 3 * 280, 84 + id / 3 * 144, 270, 134};
    const SDL_Color ground = focused ? t.accent : level == 0 ? restOf(t) : (tall() ? (id / 2 + id) % 2 == 1 : odd(id)) ? t.other : t.card, ink = tile(app, rect, ground);
    app.gfx.middle(name, rect.x + 98, rect.y + 32, 30, ink, Align::Left, Title, rect.w - 112);
    app.zone(rect, id);
    return {rect, ground, ink, focused ? t.deep : level == 0 ? ink : ink::Red};
}

class AchievementsScreen : public Screen {
public:
    explicit AchievementsScreen(int chosen) : focus_{chosen} {}

    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        if (tall()) sheet_.update(input);
        const int before = focus_.id, chosen = focus_.update(app, input);
        if (chosen == GoId) return focus_.id = before, visit(app, before);
        if (chosen >= 0 && (!input.tapped || chosen == before)) visit(app, chosen);  // au doigt, un appui montre d'abord le détail
    }

    void draw(App& app) override {
        const int chosen = std::clamp(focus_.id, 0, AchievementCount - 1), level = app.achievements.level(app, chosen);
        const Achievement& one = achievementList()[static_cast<std::size_t>(chosen)];
        column(app, level > 0 ? "chat/fier" : "chat/vus", {level > 0 ? upper(tr(gradeName(level))) : "?", level > 0 ? Jaw::Grin : Jaw::Flat}, one.name, one.detail);
        if (tall()) title(app, "Succès", 0, 300), backButton(app), sheetTop = sheet_.begin(app, SafeBottom + 84);
        else app.gfx.middle("Succès", 424, 47, 54, app.theme().onBack, Align::Left, Title, 400);
        if (!tall()) app.gfx.middle(say("{0} sur {1}", {std::to_string(app.achievements.unlocked(app)), std::to_string(static_cast<int>(AchievementCount))}), 1254, 49, 24, app.theme().onBack, Align::Right, Bold, 300);
        // Le félin du grade à gauche, sa médaille à côté, et le chemin jusqu'au suivant.
        for (int i = 0; i < AchievementCount; ++i) {
            const int grade = app.achievements.level(app, i), count = Achievements::count(app, i);
            const auto [rect, ground, ink, full] = cell(app, i, achievementList()[static_cast<std::size_t>(i)].name, grade, focus_.id == i);
            const SDL_Rect face{rect.x, rect.y, 84, rect.h};
            const SDL_Color empty = mix(ground, ink, 0.2F);
            if (grade == 0) {
                app.gfx.fill(face, mix(ground, ink, 0.08F));
                app.gfx.tinted("grade/0", {face.x + 22, face.y + face.h - 42, 40, 42}, empty, empty);
                padlock(app, {rect.x + 102, rect.y + 62, 48, 54}, ink, ground);
            } else {
                gradeCat(app, grade, face, ground);
                app.gfx.draw("grade/medaille-" + std::to_string(grade), rect.x + 88.0F, rect.y + 50.0F, 0.076F);
            }
            const SDL_Rect bar{rect.x + 170, rect.y + 82, 86, 10};
            app.gfx.middle(grade == 0 ? "Verrouillé" : gradeName(grade), bar.x, rect.y + 63, 17, ink, Align::Left, Bold, bar.w);
            gauge(app, bar, app.achievements.progress(app, i), full, empty);
            app.gfx.middle(grade == GradeCount ? say("{0}, terminé", {std::to_string(count)}) : say("{0} sur {1}", {std::to_string(count), std::to_string(app.achievements.next(app, i))}),
                           bar.x, rect.y + 109, 15, ink, Align::Left, Plain, bar.w);
        }
        if (tall()) {
            sheet_.end(app, sheetTop + (AchievementCount + 1) / 2 * 142);
            app.gfx.middle(say("{0} sur {1}", {std::to_string(app.achievements.unlocked(app)), std::to_string(static_cast<int>(AchievementCount))}), ScreenWidth - 20, backTop() + 34, 22, app.theme().onBack, Align::Right, Bold, 200);
            return bottomButton(app, "Ouvrir", GoId);
        }
        footer(app, {{Action::Confirm, "Ouvrir"}, {Action::Back, "Retour"}}, 424);
    }

private:
    static constexpr int GoId = 500;
    Sheet sheet_;

    // L'endroit où ce succès se gagne.
    static void visit(App& app, int id) {
        const auto pick = [&](bool player) {
            if (isPlayerKey(app.settings.bot) == player) return;
            app.settings.bot = player ? playerKey(famousPlayers().front().key, PlayerLevels[0]) : std::string(bots().front().key);
        };
        switch (id) {
            case BeatBots: pick(false); return app.push(makeBotsScreen());
            case BeatPlayers: pick(true); return app.push(makeBotsScreen());
            case PlayTogether: return app.push(makeHotseatScreen());
            case PlayOnline: return app.push(makeLichessScreen());
            case SolvePuzzles: return app.push(makePuzzlesScreen());
            case FollowPath: return app.push(makePathScreen());
            case BeatClock: return app.push(makeRushScreen());
            case KnowOpenings: return app.push(makeOpeningsScreen());
            case FinishLessons: return app.push(makeCoursesScreen());
            case ReplayFamous: return app.push(makeFamousGamesScreen());
            case KeepStreak: return app.push(makeDailyScreen());
            default: return app.push(makeMistakesScreen());
        }
    }

    Focus focus_;
};

class StrengthsScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        if (!started_) {
            started_ = true;
            app.skills.update(app);
            app.skills.takeRaised();  // on les a sous les yeux
        }
        if (input.action == Action::L || input.action == Action::R) return open(app, 1 - tab_);
        if (focus_.id < 0) focus_.id = first(app);
        if (tall()) sheet_.update(input);
        const int before = focus_.id;
        int chosen = focus_.update(app, input);
        const bool go = chosen == GoId;
        if (go) focus_.id = chosen = before;
        if (chosen >= TabId) return open(app, chosen - TabId);
        if (chosen < 0) return;
        if (tab_ == 1) return app.push(makePuzzleScreen(PuzzleSource::Local, themes()[static_cast<std::size_t>(chosen)]->key));
        // Une compétence s'entraîne sur ses problèmes, ou en jouant ; au doigt, un appui montre d'abord le détail.
        if (input.tapped && !go && chosen != before) return;
        const std::vector<const char*>& keys = skillList()[static_cast<std::size_t>(chosen)].themes;
        if (chosen == SkillEndgame) app.push(makeEndgamesScreen());
        else if (!keys.empty()) app.push(makePuzzleScreen(PuzzleSource::Local, keys[app.random() % keys.size()]));
        else app.toast("Celle-ci se gagne en jouant des parties");
    }

    void resumed(App& app) override { app.skills.update(app); }

    void draw(App& app) override {
        if (tall()) title(app, "Compétences"), backButton(app);
        tabs(app, {tr("Compétences"), tr("À travailler")}, tab_, {424, 24, 830, 46}, 34, TabId);
        if (tab_ == 0) drawSkills(app);
        else drawThemes(app);
    }

private:
    static constexpr int TabId = 100, GoId = 500;
    Sheet sheet_;

    void open(App& app, int tab) {
        if (tab == tab_) return;
        sheet_.offset = sheet_.speed = 0;
        tab_ = tab;
        focus_.id = first(app);
        app.audio.play("cran");
    }

    int first(const App& app) const { return tab_ == 0 ? 0 : std::max(0, weakest(app)); }

    // --- Compétences
    void drawSkills(App& app) {
        const int chosen = std::clamp(focus_.id, 0, SkillCount - 1);
        const Skill& skill = skillList()[static_cast<std::size_t>(chosen)];
        const Skills& mine = app.skills;
        const int level = mine.level(chosen), total = mine.total(chosen);
        const std::string counted = chosen == SkillPrecision || skill.themes.empty() ? say("{0} en partie.", {std::to_string(total)})
            : chosen == SkillEndgame ? say("{0} contre Stockfish, {1} en problèmes.", {std::to_string(mine.games(chosen)), std::to_string(mine.puzzles(chosen))})
                                     : say("{0} en partie, {1} en problèmes.", {std::to_string(mine.games(chosen)), std::to_string(mine.puzzles(chosen))});
        column(app, level > 0 ? "chat/joi" : "chat/vus", {level > 0 ? upper(tr(skillRank(level))) : "?", level > 0 ? Jaw::Grin : Jaw::Flat}, skill.name, tr(skill.detail) + " " + counted);
        if (tall()) sheetTop = sheet_.begin(app, SafeBottom + 84);
        for (int i = 0; i < SkillCount; ++i) drawSkill(app, i);
        if (tall()) {
            sheet_.end(app, sheetTop + (SkillCount + 1) / 2 * 142);
            return bottomButton(app, "S'entraîner", GoId);
        }
        footer(app, {{Action::Confirm, "S'entraîner"}, {Action::L, "Onglet"}, {Action::Back, "Retour"}}, 424);
    }

    void drawSkill(App& app, int id) const {
        const SDL_Rect face = badge(app, id, skillList()[static_cast<std::size_t>(id)].name, app.skills.level(id), app.skills.total(id), app.skills.next(id));
        icon(app, id, {face.x + 6, face.y + face.h / 2 - 36, 72, 72});
    }

    // Une compétence : son rang, et le chemin jusqu'au suivant. Renvoie la place du dessin.
    SDL_Rect badge(App& app, int id, const char* name, int level, int count, int next) const {
        const auto [rect, ground, ink, full] = cell(app, id, name, level, focus_.id == id);
        const SDL_Rect face{rect.x, rect.y, 84, rect.h};
        app.gfx.fill(face, faceOf(app, id));
        const int x = rect.x + 98, right = rect.x + rect.w - 14;
        const int width = app.gfx.middle(level == 5 ? say("{0}, terminé", {std::to_string(count)}) : say("{0} sur {1}", {std::to_string(count), std::to_string(next)}), right, rect.y + 69, 16, ink, Align::Right, Plain, 92);
        app.gfx.middle(level == 0 ? "À gagner" : skillRank(level), x, rect.y + 68, 20, ink, Align::Left, Bold, right - x - width - 8);
        gauge(app, {x, rect.y + 92, right - x, 16}, level == 5 ? 1.0F : count / static_cast<float>(next), full, mix(ground, ink, 0.2F));
        return face;
    }
    static SDL_Color faceOf(const App& app, int id) { return odd(id) ? app.gfx.lightSquare() : app.gfx.darkSquare(); }

public:
    static void icon(App& app, int id, const SDL_Rect& rect) {
        const auto piece = [&](chess::PieceType type, chess::Color color, bool scared = false) { app.gfx.piece({type, color}, rect, 255, scared); };
        const SDL_Rect small{rect.x + 12, rect.y + 12, rect.w - 24, rect.h - 24};
        switch (id) {
            case SkillMate: return piece(chess::PieceType::King, chess::Color::Black, true);
            case SkillFork: return piece(chess::PieceType::Knight, chess::Color::White);
            case SkillPin: return piece(chess::PieceType::Bishop, chess::Color::White);
            case SkillSkewer: return piece(chess::PieceType::Rook, chess::Color::White);
            case SkillDiscovery: return piece(chess::PieceType::Queen, chess::Color::White);
            case SkillWon: return app.gfx.sign("signe/griffes", rect);
            case SkillSacrifice: return medal(app, "brillant", small);
            case SkillCastle: return piece(chess::PieceType::King, chess::Color::White);
            case SkillPromotion: return piece(chess::PieceType::Pawn, chess::Color::White);
            case SkillPassing: return piece(chess::PieceType::Pawn, chess::Color::Black);
            case SkillEndgame: return piece(chess::PieceType::Rook, chess::Color::Black);
            default: return medal(app, "meilleur", small);
        }
    }

private:
    // --- Thèmes
    void drawThemes(App& app) {
        const int weak = weakest(app);
        if (focus_.id < 0) focus_.id = weak < 0 ? 0 : weak;
        if (weak < 0) {
            column(app, "chat/vus", {"?", Jaw::Flat}, "Points faibles", "Résolvez des problèmes : le chat repère ce que vous ratez le plus.");
        } else {
            const PuzzleTheme& theme = *themes()[static_cast<std::size_t>(weak)];
            const int value = app.settings.themePercent(theme.key);
            column(app, value < 60 ? "chat/dou" : "chat/joi", {percent(value), value < 60 ? Jaw::Pout : Jaw::Grin}, theme.name,
                   value < 60 ? "C'est ce que vous ratez le plus. « À votre niveau » vous en donnera plus souvent." : "Votre thème le moins sûr, et déjà bien maîtrisé.");
        }
        if (tall()) {
            const int from = sheet_.begin(app);
            card(app, {16, from, 528, 62 + 7 * 72 + 8}, 0, 0, 7, 72);
            card(app, {16, from + 584, 528, 62 + 4 * 72 + 8}, 1, 7, 4, 72);
            card(app, {16, from + 952, 528, 62 + 3 * 72 + 8}, 2, 11, 3, 72);
            return sheet_.end(app, from + 1246);
        }
        card(app, {424, 84, 410, 572}, 0, 0, 7, 72);
        card(app, {844, 84, 410, 316}, 1, 7, 4, 62);
        card(app, {844, 410, 410, 246}, 2, 11, 3, 60);
        footer(app, {{Action::Confirm, "S'entraîner"}, {Action::L, "Onglet"}, {Action::Back, "Retour"}}, 424);
    }

    // Tactique, mats, finales ; « Toutes les finales » n'est pas un thème à travailler.
    static const std::vector<const PuzzleTheme*>& themes() {
        static const std::vector<const PuzzleTheme*> list = [] {
            std::vector<const PuzzleTheme*> found;
            for (const auto& [name, keys] : puzzleFamilies()) {
                for (const std::string key : keys) {
                    for (const PuzzleTheme& theme : puzzleThemes()) if (key == theme.key && key != "endgame") found.push_back(&theme);
                }
            }
            return found;
        }();
        return list;
    }

    static int weakest(const App& app) {
        int found = -1, lowest = 101;
        for (std::size_t i = 0; i < themes().size(); ++i) {
            const int value = app.settings.themePercent(themes()[i]->key);
            if (value >= 0 && value < lowest) lowest = value, found = static_cast<int>(i);
        }
        return found;
    }

    void card(App& app, const SDL_Rect& rect, int family, int first, int count, int step) const {
        const Theme& t = app.theme();
        const SDL_Color ink = tile(app, rect, family == 1 ? t.other : t.card);
        app.gfx.middle(puzzleFamilies()[static_cast<std::size_t>(family)].first, rect.x + 24, rect.y + 34, 38, ink, Align::Left, Title, rect.w - 48);
        for (int i = 0; i < count; ++i) {
            const PuzzleTheme& theme = *themes()[static_cast<std::size_t>(first + i)];
            const SDL_Rect row{rect.x, rect.y + 62 + i * step, rect.w, step};
            const bool focused = focus_.id == first + i && !tall();
            const SDL_Color word = focused ? tile(app, row, t.accent) : ink;
            const int middle = row.y + row.h / 2, value = app.settings.themePercent(theme.key);
            const auto known = app.settings.themeResults.find(theme.key);
            const int tried = known == app.settings.themeResults.end() ? 0 : static_cast<int>(known->second.size());
            app.gfx.middle(theme.name, row.x + 24, middle - 12, 20, word, Align::Left, Bold, row.w - 130);
            gauge(app, {row.x + 24, middle + 5, row.w - 142, 16}, value / 100.0F, focused ? word : value < 60 ? ink::Red : Good, withAlpha(word, 45));
            if (value >= 0) app.gfx.middle(percent(value), row.x + row.w - 24, middle, 38, word, Align::Right, Title, 90);
            else app.gfx.middle(tried == 0 ? tr("à essayer") : say("encore {0}", {std::to_string(static_cast<int>(Settings::ThemeNeeded) - tried)}), row.x + row.w - 24, middle, 17, word, Align::Right, Plain, 90);
            app.zone(row, first + i);
        }
    }

    Focus focus_{-1};
    int tab_ = 0;
    bool started_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeStrengthsScreen() { return std::make_unique<StrengthsScreen>(); }
std::unique_ptr<Screen> makeAchievementsScreen(int chosen) { return std::make_unique<AchievementsScreen>(chosen); }

void gatherNews(App& app) {
    app.achievements.watch(app);
    if (const int raised = app.achievements.takeRaised(); raised >= 0) {
        const std::string name = tr(achievementList()[static_cast<std::size_t>(raised)].name);
        const int grade = app.achievements.level(app, raised);
        News one{grade < 4 ? say("Succès débloqué : {0} !", {name}) : say("{0} : vous passez {1} !", {name, tr(gradeName(grade))}),
                 grade < 4 ? tr("Succès débloqué") : say("Nouveau grade : {0}", {tr(gradeName(grade))}), name};
        one.success = raised;
        app.announce(std::move(one));
    }
    app.skills.update(app);
    const std::vector<int> raised = app.skills.takeRaised();
    if (raised.empty()) return;
    // Plusieurs d'un coup : la plus avancée.
    const int best = *std::max_element(raised.begin(), raised.end(), [&](int a, int b) { return app.skills.level(a) < app.skills.level(b); });
    const std::string name = tr(skillList()[static_cast<std::size_t>(best)].name), rank = tr(skillRank(app.skills.level(best)));
    News one{say("{0} : vous passez {1} !", {name, rank}), say("Nouveau grade : {0}", {rank}), name};
    one.skill = best;
    app.announce(std::move(one));
}

void drawNews(App& app, const News& one, const SDL_Rect& rect) {
    const SDL_Rect face{rect.x, rect.y, rect.h, rect.h};
    if (!tall()) app.gfx.fill({rect.x - 4, rect.y - 4, rect.w + 8, rect.h + 8}, app.theme().deep);
    const SDL_Color ink = tile(app, rect, ink::Cream);
    if (one.success >= 0) {
        gradeCat(app, app.achievements.level(app, one.success), face, app.theme().deep);
    } else if (one.skill >= 0) {
        app.gfx.fill(face, app.gfx.darkSquare());
        StrengthsScreen::icon(app, one.skill, {face.x + 8, face.y + 8, face.w - 16, face.h - 16});
    } else {
        const Gfx::Clipped clipped(app.gfx, face);
        app.gfx.fill(face, groundOf(app, one.bot));
        app.gfx.draw("bot/" + one.bot, face.x + 4.0F, face.y + 6.0F, (face.w - 8) / 200.0F);
    }
    const int x = face.x + face.w + 14, room = rect.x + rect.w - 12 - x;
    app.gfx.middle(one.label, x, rect.y + rect.h / 2 - 17, 16, ink, Align::Left, Bold, room);
    app.gfx.middle(one.name, x, rect.y + rect.h / 2 + 13, 32, ink, Align::Left, Title, room);
}
