// Profil : niveau estimé, précision, ouvertures et résultats contre chaque bot.
#include "bots.hpp"
#include "puzzle_path.hpp"
#include "puzzles.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {

using chess::Color;

class ProfileScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        if (tall()) sheet_.update(input);
        const int before = focus_.id, chosen = focus_.update(app, input);
        if (chosen == 0 || input.action == Action::X) app.push(makeHistoryScreen());
        else if (chosen == 1 || input.action == Action::Y) app.push(makeMistakesScreen());
        else if (chosen == 2 || input.action == Action::R) app.push(makeStrengthsScreen());
        else if (chosen == 3) app.push(makeAchievementsScreen());
        else if (chosen >= GradeId && (!input.tapped || chosen == before)) app.push(makeAchievementsScreen(shown(app, chosen)));  // au doigt, un appui montre d'abord lequel
    }

    void resumed(App&) override { fresh_ = false; }

    void draw(App& app) override {
        if (!fresh_) {
            stats_ = app.history.statistics();
            fresh_ = true;
        }
        const int missing = std::max(1, GamesForElo - static_cast<int>(rated()));
        if (tall()) title(app, "Mon profil");
        if (focus_.id >= GradeId) {
            const int id = shown(app, focus_.id), grade = app.achievements.level(app, id);
            const Achievement& one = achievementList()[static_cast<std::size_t>(id)];
            column(app, grade > 0 ? "chat/fier" : "chat/vus", {grade > 0 ? upper(tr(gradeName(grade))) : "?", grade > 0 ? Jaw::Grin : Jaw::Flat}, one.name, one.detail);
        } else column(app, "chat/cote", {stats_.elo > 0 ? std::to_string(stats_.elo) : "?"}, "Elo estimé",
               stats_.elo > 0 ? tr(levelText(stats_.elo)) + ", " + plural(static_cast<std::size_t>(stats_.eloGames), "partie contre un bot", "parties contre des bots")
                              : say("Encore {0} contre un bot", {plural(static_cast<std::size_t>(missing), "partie", "parties")}));
        if (tall()) {
            int y = sheet_.begin(app);
            drawFigures(app, {16, y, 528, 212});
            y += 220;
            drawAchievements(app, {16, y, 528, 60}, {16, y + 60, 528, 66});
            y += 134;
            y = drawLinks(app, y);
            drawBots(app, {16, y, 528, 84});
            y += stats_.bots.empty() ? 92 : 92 * std::min(3, static_cast<int>(stats_.bots.size()));
            drawAccuracy(app, {16, y, 528, 232});
            drawOpenings(app, {16, y + 240, 528, stats_.openings.empty() ? 160 : 74 + 42 * std::min(4, static_cast<int>(stats_.openings.size()))});
            y += 240 + (stats_.openings.empty() ? 168 : 82 + 42 * std::min(4, static_cast<int>(stats_.openings.size())));
            sheet_.end(app, y);
            backButton(app);
            return;
        }
        drawFigures(app, {424, 24, 830, 116});
        drawAccuracy(app, {424, 150, 410, 232});
        drawOpenings(app, {844, 150, 410, 232});
        drawBots(app, {424, 392, 830, 92});
        drawAchievements(app, {424, 494, 270, 69}, {704, 494, 550, 69});
        drawLinks(app, 0);
        footer(app, {{Action::Confirm, "Ouvrir"}, {Action::X, "Mes parties"}, {Action::Y, "Mes erreurs"}, {Action::R, "Compétences"}, {Action::Back, "Retour"}}, Content.x);
    }

private:
    Sheet sheet_;

    int drawLinks(App& app, int y) {
        const std::size_t due = app.revisions.due(today());
        const std::vector<std::string> weak = weakThemes(app.settings);
        std::string weakest;
        int unlocked = 0;
        for (int i = 0; i < SkillCount; ++i) unlocked += app.skills.level(i) > 0;
        for (const PuzzleTheme& theme : puzzleThemes()) if (!weak.empty() && weak.front() == theme.key) weakest = say("À travailler : {0}", {tr(theme.name)});
        const std::pair<const char*, std::string> links[3] = {
            {"Mes parties", plural(app.history.games().size(), "partie enregistrée", "parties enregistrées")},
            {"Mes erreurs", due == 0 ? tr("Rien à revoir aujourd'hui") : plural(due, "position à revoir", "positions à revoir")},
            {"Compétences", weakest.empty() ? say("{0} sur {1} débloquées", {std::to_string(unlocked), std::to_string(static_cast<int>(SkillCount))}) : weakest}};
        for (int i = 0; i < 3; ++i) {
            const SDL_Rect rect = tall() ? SDL_Rect{16, y + i * 84, 528, 76} : SDL_Rect{424 + i * 280, 573, 270, 83};
            const SDL_Color ink = choice(app, rect, focus_.id == i);
            app.gfx.middle(links[i].first, rect.x + 22, rect.y + rect.h * 32 / 83, tall() ? 34 : 38, ink, Align::Left, Title, rect.w - 70);
            app.gfx.middle(links[i].second, rect.x + 22, rect.y + rect.h * 64 / 83, tall() ? 18 : 17, ink, Align::Left, Plain, rect.w - (tall() ? 70 : 40));
            if (tall()) chevron(app, rect.x + rect.w - 24, rect.y + rect.h / 2.0F, 9, ink);
            app.zone(rect, i);
        }
        return y + 3 * 84;
    }
    static constexpr int GradeId = 10;  // les huit cases des succès
    static int shown(const App& app, int id) { return app.achievements.latest(app)[static_cast<std::size_t>(id - GradeId)]; }

    static double mean(const std::vector<double>& values) {
        return values.empty() ? 0 : std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
    }

    std::size_t rated() const {
        std::size_t count = 0;
        for (const Statistics::Bot& bot : stats_.bots) count += static_cast<std::size_t>(bot.tally.total());
        return count;
    }

    // Trois bouches pour les résultats, puis deux chiffres.
    void drawFigures(App& app, const SDL_Rect& rect) {
        const Theme& t = app.theme();
        const SDL_Color ink = tile(app, rect, t.deep);
        const Tally& all = stats_.all;
        const struct { int count; const char* one; const char* many; Jaw jaw; SDL_Color color; } parts[3] = {
            {all.won, "victoire", "victoires", Jaw::Grin, Good}, {all.drawn, "nulle", "nulles", Jaw::Flat, rgb(0x8f7cc4)}, {all.lost, "défaite", "défaites", Jaw::Pout, ink::Red}};
        for (int i = 0; i < 3; ++i) {
            const int x = tall() ? rect.x + 88 + i * 176 : rect.x + 86 + i * 148;
            const SDL_FRect mouth{x - 48.0F, rect.y + 14.0F, 96, 56};
            app.gfx.mouth(mouth, parts[i].jaw, parts[i].color);
            app.gfx.middle(std::to_string(parts[i].count), x, rect.y + 43, 42, i == 0 ? ink::Night : ink::Cream, Align::Center, Title, 84);
            app.gfx.middle(parts[i].count == 1 ? parts[i].one : parts[i].many, x, rect.y + 93, 18, ink, Align::Center, Plain, 140);
        }
        const std::pair<std::string, const char*> figures[2] = {
            {stats_.accuracy.empty() ? "−" : percent(static_cast<int>(std::lround(mean(stats_.accuracy)))), "de précision"},
            {std::to_string(app.settings.puzzleRating), "en problèmes"}};
        for (int i = 0; i < 2; ++i) {
            const int x = tall() ? rect.x + 132 + i * 264 : rect.x + 542 + i * 182, down = tall() ? 108 : 0;
            app.gfx.middle(figures[i].first, x, rect.y + 42 + down, 58 - down / 9, t.accent, Align::Center, Title, 172);
            app.gfx.middle(figures[i].second, x, rect.y + 93 + down - down / 12, 18, ink, Align::Center, Plain, 172);
        }
    }

    static SDL_Color heading(App& app, const SDL_Rect& rect, const char* text, SDL_Color ground) {
        const SDL_Color ink = tile(app, rect, ground);
        app.gfx.middle(text, rect.x + 24, rect.y + 36, 36, ink, Align::Left, Title, rect.w - 48);
        return ink;
    }

    void drawAccuracy(App& app, const SDL_Rect& rect) {
        const Theme& t = app.theme();
        const SDL_Color ink = heading(app, rect, "Votre précision", t.card);
        std::vector<double> values = stats_.accuracy;
        if (values.size() < 2) {
            app.gfx.paragraph("La courbe apparaît après deux parties analysées.", rect.x + 24, rect.y + 76, rect.w - 48, 19, ink, 120);
            return;
        }
        if (values.size() > 20) values.erase(values.begin(), values.end() - 20);
        const SDL_Rect area{rect.x + 74, rect.y + 70, rect.w - 98, rect.h - 118};
        // L'échelle s'ajuste, pour que les progrès se voient.
        const double low = std::floor(std::min(*std::min_element(values.begin(), values.end()), 90.0) / 10) * 10;
        for (int k = 0; k <= 2; ++k) {
            const double level = low + (100 - low) * k / 2;
            const int y = area.y + area.h - area.h * k / 2;
            app.gfx.fill({area.x, y, area.w, 1}, withAlpha(ink, 60));
            app.gfx.middle(std::to_string(std::lround(level)), area.x - 14, y, 18, ink, Align::Right, Plain);
        }
        const auto place = [&](std::size_t i) {
            return SDL_Point{area.x + 14 + static_cast<int>((area.w - 28) * i / (values.size() - 1)),
                             area.y + area.h - static_cast<int>(area.h * (values[i] - low) / (100 - low))};
        };
        for (std::size_t i = 0; i + 1 < values.size(); ++i) {
            const SDL_Point a = place(i), b = place(i + 1);
            app.gfx.line(a.x, a.y, b.x, b.y, 7, t.action);
        }
        for (std::size_t i = 0; i < values.size(); ++i) app.gfx.circle(place(i).x, place(i).y, values.size() > 12 ? 7 : 10, ink);
        app.gfx.middle(say("{0} dernières parties", {std::to_string(values.size())}), rect.x + 24, rect.y + rect.h - 22, 16, ink, Align::Left, Plain, rect.w - 48);
    }

    void drawOpenings(App& app, const SDL_Rect& rect) {
        const Theme& t = app.theme();
        const SDL_Color ink = heading(app, rect, "Vos ouvertures", t.other);
        if (stats_.openings.empty()) {
            app.gfx.paragraph("Terminez une partie contre un bot pour les voir ici.", rect.x + 24, rect.y + 76, rect.w - 48, 19, ink, 120);
            return;
        }
        for (int i = 0; i < std::min(4, static_cast<int>(stats_.openings.size())); ++i) {
            const Statistics::Opening& opening = stats_.openings[static_cast<std::size_t>(i)];
            const int y = rect.y + 80 + i * 42, percent = opening.tally.percent();
            const bool white = opening.color == Color::White;
            app.gfx.circle(rect.x + 33, y, 9, ink);
            if (white) app.gfx.circle(rect.x + 33, y, 7, ink::Cream);
            label(app, openingName(opening.name), rect.x + 52, y, rect.w - 260, 18, ink);
            app.gfx.fill({rect.x + rect.w - 200, y - 10, 116, 20}, withAlpha(ink, 45));
            app.gfx.fill({rect.x + rect.w - 200, y - 10, 116 * percent / 100, 20}, ink);
            app.gfx.middle(::percent(percent), rect.x + rect.w - 20, y, 18, ink, Align::Right, Bold, 60);
        }
    }

    // Une rangée de l'échiquier : les félins des derniers succès gagnés, puis un cadenas pour les suivants.
    void drawAchievements(App& app, const SDL_Rect& title, const SDL_Rect& row) {
        const SDL_Color ink = choice(app, title, focus_.id == 3);
        const std::vector<int> latest = app.achievements.latest(app);
        const int unlocked = app.achievements.unlocked(app);
        app.gfx.middle("Succès", title.x + 22, title.y + 35, 38, ink, Align::Left, Title, 140);
        app.gfx.middle(say("{0} sur {1}", {std::to_string(unlocked), std::to_string(static_cast<int>(AchievementCount))}), title.x + title.w - 20, title.y + 36, 18, ink, Align::Right, Bold, 90);
        app.zone(title, 3);
        SDL_Rect chosen{};
        SDL_Color before = app.theme().back;  // deux cases voisines ne se confondent pas
        for (int i = 0; i < 8; ++i) {
            const int x = row.x + i * row.w / 8;
            const SDL_Rect cell{x, row.y, row.x + (i + 1) * row.w / 8 - x, row.h};
            if (i < unlocked) before = gradeCat(app, app.achievements.level(app, latest[static_cast<std::size_t>(i)]), cell, before);
            else {
                const SDL_Color light = app.gfx.lightSquare(), ground = before.r == light.r && before.g == light.g && before.b == light.b ? app.gfx.darkSquare() : light;
                before = ground;
                app.gfx.fill(cell, ground);
                padlock(app, {cell.x + 18, cell.y + 16, cell.w - 36, 37}, mix(ground, inkOn(app, ground), 0.45F), ground);
            }
            app.zone(cell, GradeId + i);
            if (focus_.id == GradeId + i) chosen = cell;
        }
        if (chosen.w > 0) tall() ? outline(app, chosen) : frame(app, chosen);
    }

    void drawBots(App& app, const SDL_Rect& rect) {
        const Theme& t = app.theme();
        if (stats_.bots.empty()) {
            const SDL_Color ink = tile(app, rect, t.deep);
            app.gfx.middle("Vos adversaires les plus fréquents apparaîtront ici.", rect.x + 24, rect.y + rect.h / 2, 19, ink, Align::Left, Plain, rect.w - 48);
            return;
        }
        const int count = std::min(3, static_cast<int>(stats_.bots.size()));
        for (int i = 0; i < count; ++i) {
            const Statistics::Bot& bot = stats_.bots[static_cast<std::size_t>(i)];
            const BotProfile& profile = botByKey(bot.key);
            const SDL_Rect cell = tall() ? SDL_Rect{rect.x, rect.y + i * 92, rect.w, rect.h} : SDL_Rect{rect.x + i * 280, rect.y, 270, rect.h};
            const SDL_Color ink = tile(app, cell, t.deep);
            avatar(app, profile.key, {cell.x, cell.y, 96, rect.h}, groundOf(app, profile.key));
            app.gfx.middle(shortName(profile.name), cell.x + 112, cell.y + (tall() ? 29 : 34), 36, ink, Align::Left, Title, 150);
            const int parts[3] = {bot.tally.won, bot.tally.drawn, bot.tally.lost};
            const SDL_Color colors[3] = {rgb(0x43c98f), t.soft, rgb(0xff7a63)};
            int x = cell.x + 112;
            if (tall()) app.gfx.middle(std::to_string(profile.elo), cell.x + cell.w - 24, cell.y + cell.h / 2, 36, ink, Align::Right, Title, 100);
            for (int k = 0; k < 3; ++k) x += app.gfx.middle(std::to_string(parts[k]), x, cell.y + (tall() ? 62 : 70), 20, colors[k], Align::Left, Bold) + 16;
        }
    }

    Focus focus_;
    Statistics stats_;
    bool fresh_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeProfileScreen() { return std::make_unique<ProfileScreen>(); }
