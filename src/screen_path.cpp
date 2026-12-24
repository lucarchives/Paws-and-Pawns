// Parcours de problèmes : dix rangs de dix niveaux, de plus en plus difficiles.
#include "puzzle_path.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>

namespace {

class PathScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        if (rank_ < 0) select(currentLevel(app.settings));
        if (input.action == Action::L || input.action == Action::R) {
            const int rank = std::clamp(rank_ + (input.action == Action::R ? 1 : -1), 0, RankCount - 1);
            if (rank != rank_) select(rank * LevelsPerRank);
            return;
        }
        const int chosen = focus_.update(app, input);
        if (focus_.id >= 0 && focus_.id < LevelsPerRank) level_ = rank_ * LevelsPerRank + focus_.id;
        if (chosen >= 100 && chosen < 100 + RankCount) {
            rank_ = chosen - 100;
            level_ = rank_ * LevelsPerRank;
            return;
        }
        // Au doigt, toucher un niveau le sélectionne ; « Jouer » le lance.
        const bool launch = input.action == Action::Plus || chosen == PlayId ||
                            (chosen >= 0 && chosen < LevelsPerRank && !input.tapped);
        if (!launch) return;
        if (!levelOpen(app.settings, level_)) return app.toast("Terminez d'abord le niveau précédent");
        app.push(makeLevelScreen(level_));
    }

    void draw(App& app) override {
        if (rank_ < 0) select(currentLevel(app.settings));
        const Theme& t = app.theme();
        const Settings& s = app.settings;
        const SDL_Color ink = tile(app, {0, 0, ScreenWidth, ScreenHeight}, t.deep);
        const int width = app.gfx.middle("Parcours", 40, 52, 72, ink, Align::Left, Title, 380);
        app.gfx.middle(say("{0} étoiles sur {1}", {std::to_string(totalStars(s)), std::to_string(LevelCount * 3)}), 40 + width + 32, 60, 20, t.soft, Align::Left, Plain, 690 - width);
        for (int i = 0; i < RankCount; ++i) {
            const SDL_Rect rect{760 + i % 5 * 97, 24 + i / 5 * 45, 91, 39};
            const bool open = levelOpen(s, i * LevelsPerRank);
            const SDL_Color word = tile(app, rect, i == rank_ ? t.accent : t.raised);
            app.gfx.middle(ranks()[i].name, rect.x + 45, rect.y + 20, 25, i == rank_ ? word : withAlpha(word, open ? 255 : 120), Align::Center, Title, 85);
            if (focus_.id == 100 + i) frame(app, rect);
            app.zone(rect, 100 + i);
        }

        // Dix niveaux, dix dents : crème une fois réussies, ambre sous le curseur, rouges tant qu'elles sont fermées.
        constexpr float Bend = 0.16F, Margin = 70, Step = (1200 - 2 * Margin) / LevelsPerRank;
        const SDL_FRect mouth{40, 246, 1200, 330};
        app.gfx.tinted("regard/parcours", {436, 132, 408, 128}, t.deep, ink::Cream);
        app.gfx.mouth(mouth, Jaw::Grin, t.jaw, Bend);
        const SDL_Color dim = mix(t.jaw, ink::Night, 0.25F);
        for (int i = 0; i < LevelsPerRank; ++i) {
            const int level = rank_ * LevelsPerRank + i, stars = s.levelStars(level);
            const bool open = levelOpen(s, level), selected = level == level_;
            const float left = Margin + i * Step + 3, right = left + Step - 6;
            const SDL_Color ground = selected ? t.accent : open ? ink::Cream : dim;
            app.gfx.tooth(mouth, Jaw::Grin, Bend, left / mouth.w, right / mouth.w, 13, ground);
            const auto [up, low] = Gfx::lipsAt(mouth, Jaw::Grin, Bend, (left + right) / 2 / mouth.w);
            const float height = low - up;
            const int x = static_cast<int>(mouth.x + (left + right) / 2), y = static_cast<int>((up + low) / 2) - (height > 190 ? 16 : i == 0 || i == 9 ? 30 : 20);
            const SDL_Color word = open || selected ? ink::Night : mix(t.jaw, ink::Cream, 0.25F);
            app.gfx.middle(std::to_string(i + 1), x, y, height > 190 ? 84 : height > 150 ? 72 : 58, word, Align::Center);
            for (int k = 0; k < 3 && open; ++k) {
                app.gfx.tinted(k < stars ? "signe/etoile" : "signe/etoile-vide", {x - 34 + k * 23, y + (height > 190 ? 48 : height > 150 ? 42 : 36), 22, 21}, word, word);
            }
            app.zone({static_cast<int>(mouth.x + left), static_cast<int>(up), static_cast<int>(right - left), static_cast<int>(height)}, i);
        }

        const bool open = levelOpen(s, level_);
        const int name = app.gfx.middle(levelName(level_), 40, 626, 50, t.accent, Align::Left, Title, 380);
        const std::string rule = open ? say("Difficulté {0}. Trouvez au moins 3 problèmes sur 5 du premier coup pour débloquer la suite.", {std::to_string(levelRating(level_))})
                                      : tr("Verrouillé : terminez le niveau précédent pour l'ouvrir.");
        app.gfx.paragraph(rule, 40 + name + 26, 604, 890 - name - 26, 17, ink, 46);
        const SDL_Rect go{960, 592, 280, 68};
        const SDL_Color word = tile(app, go, !open ? t.raised : focus_.id == PlayId ? t.accent : t.action);
        app.gfx.middle(!open ? "Verrouillé" : s.levelStars(level_) > 0 ? "Rejouer" : "Jouer", go.x + 140, go.y + 34, 44, word, Align::Center, Title, 256);
        if (focus_.id == PlayId) frame(app, go);
        app.zone(go, PlayId);
        hints(app, {40, 675, 1200, 28}, {{Action::Confirm, "Jouer"}, {Action::L, "Rang précédent"}, {Action::R, "Rang suivant"}, {Action::Back, "Retour"}}, ink);
    }

private:
    void select(int level) {
        level_ = level;
        rank_ = level / LevelsPerRank;
        focus_.id = level % LevelsPerRank;
    }

    static constexpr int PlayId = 200;
    Focus focus_;
    int rank_ = -1, level_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makePathScreen() { return std::make_unique<PathScreen>(); }
