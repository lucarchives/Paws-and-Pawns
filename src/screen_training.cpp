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
        if (tall()) sheet_.update(input);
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
        const int from = tall() ? sheet_.begin(app, SafeBottom + 84) : 0, side = tall() ? 126 : 104;
        note(app, "Vous jouez", tall() ? 16 : 26, tall() ? from + 10 : 107, 430);
        static const char* sides[4] = {"Blancs", "Noirs", "Hasard", "Les deux"};
        static const char* cats[4] = {"blanc/vus", "chat/vus", "camp/hasard", "camp/deux"};
        for (int i = 0; i < 4; ++i) {
            static constexpr int order[4] = {0, 1, 3, 2};
            const SDL_Rect rect{tall() ? 16 + i * 134 : 26 + i * 110, tall() ? from + 26 : 124, side, tall() ? 156 : 140}, face{rect.x, rect.y, side, rect.h - 34};
            const bool on = app.settings.trainSide == order[i];
            const SDL_Color ground = on ? t.accent : restOf(t), ink = tile(app, rect, ground);
            {
                const Gfx::Clipped clipped(app.gfx, face);
                const float scale = side / 228.0F;
                app.gfx.cat(cats[i], rect.x + 14 * scale, rect.y - 4 * scale + 4, scale, ground);
            }
            app.gfx.middle(sides[i], rect.x + side / 2, rect.y + rect.h - 18, 18, ink, Align::Center, Bold, side - 4);
            if (focus_.id == i) frame(app, rect);
            app.zone(rect, i);
        }

        note(app, "Adversaire", tall() ? 16 : 26, tall() ? from + 206 : 293, 430);
        const SDL_Rect face = tall() ? SDL_Rect{16, from + 222, 200, 212} : SDL_Rect{26, 310, 210, 246}, box = tall() ? SDL_Rect{216, from + 222, 328, 212} : SDL_Rect{236, 310, 224, 246};
        const int inside = box.w - 36;
        const SDL_Color ink = tile(app, box, t.card);
        if (app.settings.trainSide == 2) {
            app.gfx.fill(face, app.theme().stage);
            {
                const Gfx::Clipped clipped(app.gfx, face);
                app.gfx.cat("camp/deux", face.x + (face.w - 168) / 2.0F, face.y + 10, 0.84F, app.theme().stage);
            }
            app.gfx.middle("Sans adversaire", box.x + 18, box.y + 32, 32, ink, Align::Left, Title, inside);
            app.gfx.paragraph("Vous déplacez les deux camps, pour essayer une idée ou refaire une partie.", box.x + 18, box.y + 58, inside, 18, ink, 140);
        } else {
            const BotProfile& bot = botByKey(app.settings.bot);
            const std::string name = bot.key;
            namedCat(app, name.substr(0, name.find('@')), bot.name, face, app.theme().stage, -13);
            app.gfx.middle(std::to_string(bot.elo), box.x + 20, box.y + 44, 52, ink);
            if (tall()) app.gfx.middle(bot.name, box.x + box.w - 20, box.y + 46, 30, ink, Align::Right, Title, 180);
            app.gfx.paragraph(bot.title, box.x + 20, box.y + 78, inside, 18, ink, tall() ? 50 : 76);
            for (int i = 0; i < 2; ++i) {
                const SDL_Rect rect = tall() ? SDL_Rect{box.x + 16 + i * 150, box.y + box.h - 78, 146, 64} : SDL_Rect{box.x + 20 + i * 96, box.y + 180, 88, 50};
                const bool focused = focus_.id == Previous + i;
                const SDL_Color arrow = pick(app, rect, focused, t.deep);
                const float x = rect.x + rect.w / 2.0F, y = rect.y + rect.h / 2.0F, d = i == 0 ? -1.0F : 1.0F;
                app.gfx.triangle({x + 9 * d, y}, {x - 8 * d, y - 13}, {x - 8 * d, y + 13}, arrow);
                app.zone(rect, Previous + i);
            }
        }
        if (!tall()) {
            const SDL_Rect go{26, 568, 434, 86};
            const SDL_Color word = pick(app, go, focus_.id == Start, t.deep);
            app.gfx.middle("Commencer", go.x + 26, go.y + 43, 52, word, Align::Left, Title, 310);
            key(app, "+", go.x + go.w - 46, go.y + 43, 21, word, focus_.id == Start ? t.accent : t.deep);
            app.zone(go, Start);
        }

        const int eyes = from + 484;
        app.gfx.middle("Le chat garde l'œil sur...", tall() ? 16 : 500, tall() ? from + 460 : 58, tall() ? 34 : 38, t.onBack, Align::Left, Title, tall() ? 528 : 754);
        static const std::pair<const char*, const char*> aids[AidCount] = {
            {"Bilan en direct", "Chaque coup est jugé et expliqué dès qu'il est joué"},
            {"Coups possibles", "Les cases où va la pièce que vous touchez"},
            {"Menaces", "Vos pièces en danger, et ce que prépare l'adversaire"},
            {"Meilleurs coups", "Les trois meilleurs coups selon Stockfish"},
            {"Pré-coups", "Préparez vos coups pendant que l'adversaire réfléchit"},
            {"Prévenir avant une gaffe", "Si votre coup perd beaucoup, le chat vous laisse l'annuler"},
        };
        for (int i = 0; i < AidCount; ++i) {
            const SDL_Rect rect = tall() ? SDL_Rect{16, eyes + i * 86, 528, 80} : SDL_Rect{500, 96 + i * 94, 754, 87};
            const bool on = app.settings.trainAids[i], focused = focus_.id == Aids + i && !tall();
            const int left = rect.x + (tall() ? 18 : 34), room = tall() ? 396 : 560;
            const SDL_Color ground = focused ? t.accent : on ? t.deep : restOf(t), text = tile(app, rect, ground);
            app.gfx.middle(aids[i].first, left, rect.y + (tall() ? 22 : 32), tall() ? 31 : 38, text, Align::Left, Title, room);
            if (tall()) app.gfx.paragraph(aids[i].second, left, rect.y + 38, room, 17, text, 40);
            else app.gfx.middle(aids[i].second, left, rect.y + 65, 18, text, Align::Left, Plain, room);
            eye(app, tall() ? SDL_Rect{rect.x + rect.w - 94, rect.y + 17, 76, 46} : SDL_Rect{rect.x + rect.w - 128, rect.y + 16, 90, 55}, on, !focused && on ? t.accent : text, ground);
            app.zone(rect, Aids + i);
        }
        if (tall()) {
            sheet_.end(app, eyes + AidCount * 86);
            bottomButton(app, "Commencer", Start);
            backButton(app);
            return;
        }
        footer(app, {{Action::Confirm, "Choisir"}, {Action::L, "Précédent"}, {Action::R, "Suivant"}, {Action::Y, "Bot au hasard"},
                     {Action::Plus, "Commencer"}, {Action::Back, "Retour"}});
    }

private:
    static constexpr int Previous = 10, Next = 11, Aids = 20, Start = 100;
    Sheet sheet_;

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
