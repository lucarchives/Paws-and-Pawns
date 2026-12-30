// Parcours de problèmes : dix rangs de dix niveaux, de plus en plus difficiles.
#include "phone.hpp"
#include "puzzle_path.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cmath>

namespace {

std::string starCount(const Settings& s) {
    const std::string mine = std::to_string(totalStars(s)), all = std::to_string(LevelCount * 3);
    std::string text = say("{0} étoiles sur {1}", {mine, all});
    // En français, 0 et 1 sont au singulier.
    if (const std::size_t plural = text.find("étoiles"); totalStars(s) < 2 && plural != std::string::npos) text.erase(plural + 7, 1);
    return text;
}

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
        if (tall()) slide(app, input);
        const int chosen = focus_.update(app, input);
        if (tall() && input.pressed) focus_.id = level_ % LevelsPerRank;  // un doigt posé pour faire glisser ne choisit rien
        if (focus_.id >= 0 && focus_.id < LevelsPerRank) level_ = rank_ * LevelsPerRank + focus_.id;
        if (chosen >= 100 && chosen < 100 + RankCount) {
            rank_ = chosen - 100;
            level_ = rank_ * LevelsPerRank;
            aim_ = 0;
            return;
        }
        if (tall() && chosen >= 0 && chosen < LevelsPerRank) aim_ = shown(chosen);
        // Au doigt, toucher un niveau le sélectionne ; « Jouer » le lance.
        const bool launch = input.action == Action::Plus || chosen == PlayId ||
                            (chosen >= 0 && chosen < LevelsPerRank && !input.tapped);
        if (!launch) return;
        if (!levelOpen(app.settings, level_)) return app.toast("Terminez d'abord le niveau précédent");
        played_ = level_, had_ = app.settings.levelStars(level_), wonAt_ = 0;
        app.push(makeLevelScreen(level_));
    }

    void resumed(App& app) override {
        if (played_ >= 0 && app.settings.levelStars(played_) > had_) wonAt_ = app.now();
    }

    void draw(App& app) override {
        if (rank_ < 0) select(currentLevel(app.settings));
        const Theme& t = app.theme();
        const Settings& s = app.settings;
        const SDL_Color ink = tile(app, {0, 0, ScreenWidth, ScreenHeight}, t.deep);
        if (tall()) return drawTall(app, ink);
        const int width = app.gfx.middle("Parcours", 40, 52, 72, ink, Align::Left, Title, 380);
        app.gfx.middle(starCount(s), 40 + width + 32, 60, 20, t.soft, Align::Left, Plain, 690 - width);
        for (int i = 0; i < RankCount; ++i) {
            const SDL_Rect rect{760 + i % 5 * 97, 24 + i / 5 * 45, 91, 39};
            const bool open = levelOpen(s, i * LevelsPerRank);
            const SDL_Color word = pick(app, rect, i == rank_, t.raised);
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
                star(app, level, k, stars, {x - 34 + k * 23, y + (height > 190 ? 48 : height > 150 ? 42 : 36), 22, 21}, word);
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
        hints(app, {40, 675, 1200, 28}, Web ? std::vector<Hint>{{Action::Back, "Retour"}} : std::vector<Hint>{{Action::Confirm, "Jouer"}, {Action::L, "Rang précédent"}, {Action::R, "Rang suivant"}, {Action::Back, "Retour"}}, ink);
    }

private:
    // Une étoile d'une dent ; celles qu'on vient de gagner s'y plantent l'une après l'autre.
    void star(App& app, int level, int k, int stars, const SDL_Rect& rect, SDL_Color ink) const {
        const bool fresh = wonAt_ != 0 && !app.motion.still && level == played_ && k >= had_ && k < stars;
        const float u = fresh ? (app.now() - wonAt_) / 1000.0F - 0.35F - (k - had_) * 0.16F : 9, back = std::clamp(u / 0.3F, 0.0F, 1.0F) - 1;
        const float grown = u >= 0.3F ? 1 : std::max(0.02F, 1 + 3.4F * back * back * back + 2.4F * back * back);
        const Gfx::Squashed planted(app.gfx, {rect.x + rect.w / 2.0F, rect.y + rect.h / 2.0F}, grown, grown);
        app.gfx.tinted(k < stars && u > 0 ? "signe/etoile" : "signe/etoile-vide", rect, ink, ink);
    }

    // Au téléphone, la bouche ne bouge pas : seules ses dents glissent, et les lèvres coupent celles du bord.
    static constexpr float Corner = 16, Gum = 14, Side = 20, Tooth = 104;
    static constexpr int Whole = static_cast<int>(2 * Side + LevelsPerRank * Tooth);
    static float inside() { return ScreenWidth - 2 * (Corner + Gum); }
    static float most() { return static_cast<float>(Whole) - inside(); }

    // Où glisser pour bien voir cette dent, et le début de sa voisine.
    float shown(int tooth) const {
        const float left = Side + static_cast<float>(tooth) * Tooth;
        return std::clamp(std::clamp(teeth_.offset, left + Tooth * 1.6F - inside(), left - Tooth * 0.6F), 0.0F, most());
    }

    void slide(App& app, const Input& input) {
        // Le même élan que les pages qui défilent, couché sur le côté.
        Input across = input;
        std::swap(across.x, across.y);
        across.dragY = input.dragX;
        const SDL_Point point{across.x, across.y};
        if ((input.pressed && SDL_PointInRect(&point, &teeth_.view)) || input.wheel != 0) aim_ = -1;
        teeth_.update(across, Whole);
        if (aim_ < 0) return;
        teeth_.speed = 0;
        teeth_.offset = app.motion.still || std::fabs(aim_ - teeth_.offset) < 0.5F ? aim_ : teeth_.offset + (aim_ - teeth_.offset) * 0.14F;
        if (teeth_.offset == aim_) aim_ = -1;
    }

    void drawTall(App& app, SDL_Color ink) {
        const Theme& t = app.theme();
        const Settings& s = app.settings;
        backButton(app, {}, true);
        app.gfx.middle("Parcours", 92, backTop() + 32, 50, ink, Align::Left, Title, 230);
        app.gfx.middle(starCount(s), ScreenWidth - 20, backTop() + 34, 19, t.soft, Align::Right, Plain, 220);
        int y = Content.y;
        for (int i = 0; i < RankCount; ++i) {
            const SDL_Rect rect{16 + i % 5 * 106, y + i / 5 * 66, 104, 62};
            const bool open = levelOpen(s, i * LevelsPerRank);
            const SDL_Color word = tile(app, rect, i == rank_ ? t.accent : t.raised);
            app.gfx.middle(ranks()[i].name, rect.x + 52, rect.y + 31, 27, i == rank_ ? word : withAlpha(word, open ? 255 : 120), Align::Center, Title, 94);
            app.zone(rect, 100 + i);
        }
        y += 2 * 66 + 10;
        const int foot = bottomButtonTop(), low = foot - 124, room = low - y;
        constexpr float Bend = 0.14F;
        const int eyes = room > 560 ? 156 : room > 460 ? 130 : room > 380 ? 96 : 0, jaw = std::min(420, room - eyes * 7 / 8 - 16);
        const int head = y + (room - eyes * 7 / 8 - 16 - jaw) / 2;  // la place en trop se partage au-dessus et au-dessous
        const SDL_FRect mouth{Corner, static_cast<float>(head + eyes * 7 / 8), ScreenWidth - 2 * Corner, static_cast<float>(jaw)};
        teeth_.view = {static_cast<int>(mouth.y), static_cast<int>(Corner + Gum), jaw, static_cast<int>(inside())};
        const int lip = static_cast<int>(Gfx::lipsAt(mouth, Jaw::Grin, Bend, 0.5F).first), center = ScreenWidth / 2;
        if (eyes > 0) app.gfx.tinted("regard/parcours", {center - eyes * 8 / 5, lip - eyes, eyes * 16 / 5, eyes}, t.deep, ink::Cream);
        app.gfx.mouth(mouth, Jaw::Grin, t.jaw, Bend);
        // Les chiffres et les étoiles restent à la même hauteur, et disparaissent derrière les lèvres avec leur dent.
        const int size = std::clamp(jaw / 4, 48, 88), number = static_cast<int>(mouth.y) + jaw * 37 / 100, star = number + size / 2 + 16;
        const auto cut = [&](int bottom) {
            int left = static_cast<int>(Corner + Gum);
            while (left < center && Gfx::lipsAt(mouth, Jaw::Grin, Bend, (static_cast<float>(left) - mouth.x) / mouth.w).second - Gum < static_cast<float>(bottom)) ++left;
            return SDL_Rect{left, static_cast<int>(mouth.y), ScreenWidth - 2 * left, jaw};
        };
        const SDL_Rect numbers = cut(number + size / 3), marks = cut(star + 13);
        const SDL_Color dim = mix(t.jaw, ink::Night, 0.25F);
        for (int i = 0; i < LevelsPerRank; ++i) {
            const int level = rank_ * LevelsPerRank + i, stars = s.levelStars(level);
            const bool open = levelOpen(s, level), selected = level == level_;
            const float left = Corner + Gum + Side + static_cast<float>(i) * Tooth + 5 - teeth_.offset;
            const SDL_Rect whole{static_cast<int>(left), static_cast<int>(mouth.y), static_cast<int>(Tooth) - 10, jaw};
            SDL_Rect seen{};
            const SDL_Rect opening{teeth_.view.y, teeth_.view.x, teeth_.view.h, teeth_.view.w};
            if (!SDL_IntersectRect(&whole, &opening, &seen)) continue;
            app.gfx.passing(mouth, Jaw::Grin, Bend, Gum, left, Tooth - 10, selected ? t.accent : open ? ink::Cream : dim);
            const SDL_Color word = open || selected ? ink::Night : mix(t.jaw, ink::Cream, 0.25F);
            const int x = whole.x + whole.w / 2;
            {
                const Gfx::Clipped lips(app.gfx, numbers);
                app.gfx.middle(std::to_string(i + 1), x, number - (open ? 0 : -14), size, word, Align::Center);
            }
            if (open) {
                const Gfx::Clipped lips(app.gfx, marks);
                for (int k = 0; k < 3; ++k) this->star(app, level, k, stars, {x - 40 + k * 27, star - 12, 26, 25}, word);
            }
            if (seen.w >= 44) app.zone(seen, i);
        }
        const bool open = levelOpen(s, level_);
        app.gfx.middle(levelName(level_), 20, low + 24, 42, t.accent, Align::Left, Title, ScreenWidth - 40);
        app.gfx.paragraph(open ? say("Difficulté {0}. Trouvez au moins 3 problèmes sur 5 du premier coup pour débloquer la suite.", {std::to_string(levelRating(level_))})
                               : tr("Verrouillé : terminez le niveau précédent pour l'ouvrir."), 20, low + 50, ScreenWidth - 40, 19, ink, 68);
        bottomButton(app, !open ? "Verrouillé" : s.levelStars(level_) > 0 ? "Rejouer" : "Jouer", PlayId);
    }

    void select(int level) {
        level_ = level;
        rank_ = level / LevelsPerRank;
        focus_.id = level % LevelsPerRank;
        // Elles arrivent d'un peu plus loin : on voit tout de suite qu'elles glissent.
        teeth_.offset = 0;
        aim_ = shown(focus_.id);
        teeth_.offset = std::clamp(aim_ + (aim_ > most() / 2 ? -240.0F : 240.0F), 0.0F, most());
    }

    static constexpr int PlayId = 200;
    Focus focus_;
    int rank_ = -1, level_ = 0;
    Flick teeth_;
    int played_ = -1, had_ = 0;  // le niveau lancé, et ses étoiles d'avant
    Uint32 wonAt_ = 0;
    float aim_ = -1;  // où les dents sont en train de glisser ; négatif : nulle part
};

}  // namespace

std::unique_ptr<Screen> makePathScreen() { return std::make_unique<PathScreen>(); }
