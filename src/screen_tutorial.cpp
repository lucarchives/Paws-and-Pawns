// La page de bienvenue de la première ouverture : par où commencer. Elle se revoit depuis les réglages.
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>

namespace {

class WelcomeScreen : public Screen {
public:
    explicit WelcomeScreen(bool replay) : replay_(replay) {}

    void update(App& app, const Input& input) override {
        const int chosen = focus_.update(app, input);
        if (chosen < 0 && input.action != Action::Back) return;
        app.settings.tutorialSeen = true;
        if (!app.settings.save()) app.toast("Enregistrement des réglages impossible");
        if (chosen == 0) app.replace(makeBotsScreen());
        else if (chosen == 1) app.replace(makeCoursesScreen());
        else app.pop();
    }

    void draw(App& app) override {
        const struct { const char *name, *detail; } cards[] = {
            {"Jouer contre un bot", "Du plus doux au plus féroce, à vous de choisir"},
            {"Prendre une leçon", "Depuis la marche des pièces, sans rien connaître"},
            {replay_ ? "Revenir aux réglages" : "Aller au menu", replay_ ? "Cette page y reste, tout en bas" : "Tout y est rangé, le chat vous attend"}};
        if (tall()) band.wanted = 3 * 164;
        column(app, "chat/joi", {upper(tr("Bonjour"))}, "Par où commencer ?", "La langue, les sons et la robe du chat se changent dans les réglages.");
        // À la première ouverture il n'y a rien derrière : pas de flèche de retour, la dernière tuile mène au menu.
        if (tall() && !replay_) app.gfx.middle("Bienvenue", 20, backTop() + 32, 50, app.theme().onBack, Align::Left, Title, ScreenWidth - 40);
        else title(app, "Bienvenue", Content.x, 600);
        const int step = tall() ? std::min(196, (ScreenHeight - SafeBottom - 16 - Content.y) / 3) : 186;
        for (int i = 0; i < 3; ++i) {
            const SDL_Rect rect{Content.x, Content.y + i * step, Content.w, step - 8};
            const SDL_Color ink = choice(app, rect, focus_.id == i);
            app.gfx.middle(cards[i].name, rect.x + 32, rect.y + rect.h * 74 / 178, tall() ? 50 : 64, ink, Align::Left, Title, rect.w - 64);
            app.gfx.middle(cards[i].detail, rect.x + 32, rect.y + rect.h * 126 / 178, tall() ? 19 : 21, ink, Align::Left, Plain, rect.w - 64);
            app.zone(rect, i);
        }
        std::vector<Hint> commands{{Action::Confirm, "Choisir"}};
        if (replay_) commands.push_back({Action::Back, "Retour"});
        footer(app, commands, Content.x);
    }

private:
    bool replay_;
    Focus focus_;
};

}  // namespace

std::unique_ptr<Screen> makeTutorialScreen(bool replay) { return std::make_unique<WelcomeScreen>(replay); }
