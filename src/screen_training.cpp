// Préparation d'une partie d'entraînement : camp, adversaire et aides.
#include "bots.hpp"
#include "screens.hpp"
#include "widgets.hpp"

namespace {


class TrainingScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        if (const std::string voice = app.settings.trainSide == 2 ? "" : voiceOf(app.settings.bot); voice != greeted_) {
            if (!voice.empty()) greet(app, app.settings.bot, 220);
            greeted_ = voice;
        }
        const int chosen = focus_.update(app, input);
        if (input.action == Action::Plus || chosen == Start) return start(app);
        if (input.action == Action::Y && app.settings.trainSide != 2) return randomBot(app);
        if (input.action == Action::L) return cycle(app, -1);
        if (input.action == Action::R) return cycle(app, 1);
        if (chosen < 0) return;
        if (chosen < 4) app.settings.trainSide = chosen == 2 ? 3 : chosen == 3 ? 2 : chosen;
        else if (chosen == Previous || chosen == Next) return cycle(app, chosen == Next ? 1 : -1);
        else if (chosen >= Aids) app.toggled(app.settings.trainAids[chosen - Aids] = !app.settings.trainAids[chosen - Aids]);
        app.settings.save();
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        title(app, "Entraînement", 26, 440);
        note(app, "Vous jouez", 26, 107, 430);
        static const char* sides[4] = {"Blancs", "Noirs", "Hasard", "Les deux"};
        static const char* cats[4] = {"blanc/vus", "chat/vus", "camp/hasard", "camp/deux"};
        for (int i = 0; i < 4; ++i) {
            static constexpr int order[4] = {0, 1, 3, 2};
            const SDL_Rect rect{26 + i * 110, 124, 104, 140}, face{rect.x, rect.y, 104, 106};
            const bool on = app.settings.trainSide == order[i];
            const SDL_Color ground = on ? t.accent : restOf(t), ink = tile(app, rect, ground);
            app.gfx.clip(&face);
            const float scale = 104 / 228.0F;
            app.gfx.cat(cats[i], rect.x + 14 * scale, rect.y - 4 * scale + 4, scale, ground);
            app.gfx.clip(nullptr);
            app.gfx.middle(sides[i], rect.x + 52, rect.y + 122, 18, ink, Align::Center, Bold, 100);
            if (focus_.id == i) frame(app, rect);
            app.zone(rect, i);
        }

        note(app, "Adversaire", 26, 293, 430);
        const SDL_Rect face{26, 310, 210, 246}, box{236, 310, 224, 246};
        const SDL_Color ink = tile(app, box, t.card);
        if (app.settings.trainSide == 2) {
            app.gfx.fill(face, ink::Pink);
            app.gfx.clip(&face);
            app.gfx.cat("camp/deux", face.x + 21, face.y + 10, 0.84F, ink::Pink);
            app.gfx.clip(nullptr);
            app.gfx.middle("Sans adversaire", box.x + 18, box.y + 32, 32, ink, Align::Left, Title, 192);
            app.gfx.paragraph("Vous déplacez les deux camps, pour essayer une idée ou refaire une partie.", box.x + 18, box.y + 58, 192, 18, ink, 170);
        } else {
            const BotProfile& bot = botByKey(app.settings.bot);
            const std::string name = bot.key;
            namedCat(app, name.substr(0, name.find('@')), bot.name, face, ink::Pink, -13);
            app.gfx.middle(std::to_string(bot.elo), box.x + 20, box.y + 44, 52, ink);
            app.gfx.paragraph(bot.title, box.x + 20, box.y + 78, 190, 18, ink, 76);
            for (int i = 0; i < 2; ++i) {
                const SDL_Rect rect{box.x + 20 + i * 96, box.y + 180, 88, 50};
                const bool focused = focus_.id == Previous + i;
                const SDL_Color arrow = tile(app, rect, focused ? t.accent : t.deep);
                const float x = rect.x + 44.0F, y = rect.y + 25.0F, d = i == 0 ? -1.0F : 1.0F;
                app.gfx.triangle({x + 9 * d, y}, {x - 8 * d, y - 13}, {x - 8 * d, y + 13}, arrow);
                app.zone(rect, Previous + i);
            }
        }
        const SDL_Rect go{26, 568, 434, 86};
        const SDL_Color word = tile(app, go, focus_.id == Start ? t.accent : t.deep);
        app.gfx.middle("Commencer", go.x + 26, go.y + 43, 52, word, Align::Left, Title, 310);
        key(app, "+", go.x + go.w - 46, go.y + 43, 21, word, focus_.id == Start ? t.accent : t.deep);
        app.zone(go, Start);

        app.gfx.middle("Le chat garde l'œil sur...", 500, 58, 38, t.onBack, Align::Left, Title, 754);
        static const std::pair<const char*, const char*> aids[AidCount] = {
            {"Bilan en direct", "Chaque coup est jugé et expliqué dès qu'il est joué"},
            {"Coups possibles", "Les cases où va la pièce que vous touchez"},
            {"Menaces", "Vos pièces en danger, et ce que prépare l'adversaire"},
            {"Meilleurs coups", "Les trois meilleurs coups selon Stockfish"},
            {"Pré-coups", "Préparez vos coups pendant que l'adversaire réfléchit"},
        };
        for (int i = 0; i < AidCount; ++i) {
            const SDL_Rect rect{500, 96 + i * 113, 754, 105};
            const bool on = app.settings.trainAids[i], focused = focus_.id == Aids + i;
            const SDL_Color ground = focused ? t.accent : on ? t.deep : restOf(t), text = tile(app, rect, ground);
            app.gfx.middle(aids[i].first, rect.x + 34, rect.y + 38, 42, text, Align::Left, Title, 560);
            app.gfx.middle(aids[i].second, rect.x + 34, rect.y + 77, 18, text, Align::Left, Plain, 560);
            eye(app, {rect.x + rect.w - 140, rect.y + 20, 104, 64}, on, !focused && on ? t.accent : text, ground);
            app.zone(rect, Aids + i);
        }
        footer(app, {{Action::Confirm, "Choisir"}, {Action::L, "Précédent"}, {Action::R, "Suivant"}, {Action::Y, "Bot au hasard"},
                     {Action::Plus, "Commencer"}, {Action::Back, "Retour"}});
    }

private:
    static constexpr int Previous = 10, Next = 11, Aids = 20, Start = 100;

    static void cycle(App& app, int step) {
        if (app.settings.trainSide == 2) return;
        // Parmi les bots, ou parmi les grands joueurs à la même force.
        const bool famous = isPlayerKey(app.settings.bot);
        const auto& list = famous ? players() : bots();
        const int count = static_cast<int>(list.size()), stride = famous ? 4 : 1;
        int index = 0;
        for (int i = 0; i < count; ++i) if (app.settings.bot == list[i].key) index = i;
        app.settings.bot = list[(index + step * stride + count) % count].key;
        app.settings.save();
    }

    static void start(App& app) {
        GameSetup setup;
        setup.training = true;
        setup.bot = app.settings.trainSide != 2;
        chooseSide(app, setup, app.settings.trainSide == 2 ? 0 : app.settings.trainSide);
        setup.opponent = app.settings.bot;
        resumeOr(app, setup, [&app, setup] { app.push(makeGameScreen(setup)); });
    }

    Focus focus_{Start};
    std::string greeted_;  // la dernière voix entendue
};

}  // namespace

std::unique_ptr<Screen> makeTrainingScreen() { return std::make_unique<TrainingScreen>(); }
