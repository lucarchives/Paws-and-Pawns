// Profil : niveau estimé, précision, ouvertures et résultats contre chaque bot.
#include "bots.hpp"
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
        const int chosen = focus_.update(app, input);
        if (chosen == 0 || input.action == Action::X) app.push(makeHistoryScreen());
        else if (chosen == 1 || input.action == Action::Y) app.push(makeMistakesScreen());
    }

    void resumed(App&) override { fresh_ = false; }

    void draw(App& app) override {
        if (!fresh_) {
            stats_ = app.history.statistics();
            fresh_ = true;
        }
        const int missing = std::max(1, GamesForElo - static_cast<int>(rated()));
        column(app, "chat/cote", {stats_.elo > 0 ? std::to_string(stats_.elo) : "?"}, "Elo estimé",
               stats_.elo > 0 ? tr(levelText(stats_.elo)) + ", " + plural(static_cast<std::size_t>(stats_.eloGames), "partie contre un bot", "parties contre des bots")
                              : say("Encore {0} contre un bot", {plural(static_cast<std::size_t>(missing), "partie", "parties")}));
        drawFigures(app, {424, 24, 830, 136});
        drawAccuracy(app, {424, 170, 410, 268});
        drawOpenings(app, {844, 170, 410, 268});
        drawBots(app, {424, 448, 830, 96});
        const std::size_t due = app.revisions.dueMistakes(today()).size();
        const std::pair<const char*, std::string> links[2] = {
            {"Mes parties", plural(app.history.games().size(), "partie enregistrée", "parties enregistrées")},
            {"Mes erreurs", due == 0 ? tr("Rien à revoir aujourd'hui") : plural(due, "position à revoir", "positions à revoir")}};
        for (int i = 0; i < 2; ++i) {
            const SDL_Rect rect{424 + i * 420, 554, 410, 102};
            const SDL_Color ink = choice(app, rect, focus_.id == i);
            app.gfx.middle(links[i].first, rect.x + 24, rect.y + 40, 46, ink, Align::Left, Title, 362);
            app.gfx.middle(links[i].second, rect.x + 24, rect.y + 77, 18, ink, Align::Left, Plain, 362);
            app.zone(rect, i);
        }
        footer(app, {{Action::Confirm, "Ouvrir"}, {Action::X, "Mes parties"}, {Action::Y, "Mes erreurs"}, {Action::Back, "Retour"}}, Content.x);
    }

private:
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
            const int x = rect.x + 86 + i * 148;
            const SDL_FRect mouth{x - 48.0F, rect.y + 22.0F, 96, 56};
            app.gfx.mouth(mouth, parts[i].jaw, parts[i].color);
            app.gfx.middle(std::to_string(parts[i].count), x, rect.y + 51, 42, i == 0 ? ink::Night : ink::Cream, Align::Center, Title, 84);
            app.gfx.middle(parts[i].count == 1 ? parts[i].one : parts[i].many, x, rect.y + 108, 18, ink, Align::Center, Plain, 140);
        }
        const std::pair<std::string, const char*> figures[2] = {
            {stats_.accuracy.empty() ? "−" : percent(static_cast<int>(std::lround(mean(stats_.accuracy)))), "de précision"},
            {std::to_string(app.settings.puzzleRating), "en problèmes"}};
        for (int i = 0; i < 2; ++i) {
            const int x = rect.x + 542 + i * 182;
            app.gfx.middle(figures[i].first, x, rect.y + 52, 62, t.accent, Align::Center, Title, 172);
            app.gfx.middle(figures[i].second, x, rect.y + 108, 18, ink, Align::Center, Plain, 172);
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
        const SDL_Rect area{rect.x + 74, rect.y + 78, rect.w - 98, rect.h - 134};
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
            const int y = rect.y + 88 + i * 46, percent = opening.tally.percent();
            const bool white = opening.color == Color::White;
            app.gfx.circle(rect.x + 33, y, 9, ink);
            if (white) app.gfx.circle(rect.x + 33, y, 7, ink::Cream);
            label(app, openingName(opening.name), rect.x + 52, y, 150, 18, ink);
            app.gfx.fill({rect.x + 210, y - 10, 116, 20}, withAlpha(ink, 45));
            app.gfx.fill({rect.x + 210, y - 10, 116 * percent / 100, 20}, ink);
            app.gfx.middle(::percent(percent), rect.x + rect.w - 20, y, 18, ink, Align::Right, Bold, 60);
        }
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
            const SDL_Rect cell{rect.x + i * 280, rect.y, 270, rect.h};
            const SDL_Color ink = tile(app, cell, t.deep);
            avatar(app, profile.key, {cell.x, cell.y, 96, rect.h}, groundOf(app, profile.key));
            app.gfx.middle(shortName(profile.name), cell.x + 112, cell.y + 34, 36, ink, Align::Left, Title, 150);
            const int parts[3] = {bot.tally.won, bot.tally.drawn, bot.tally.lost};
            const SDL_Color colors[3] = {rgb(0x43c98f), t.soft, rgb(0xff7a63)};
            int x = cell.x + 112;
            for (int k = 0; k < 3; ++k) x += app.gfx.middle(std::to_string(parts[k]), x, cell.y + 70, 20, colors[k], Align::Left, Bold) + 16;
        }
    }

    Focus focus_;
    Statistics stats_;
    bool fresh_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeProfileScreen() { return std::make_unique<ProfileScreen>(); }
