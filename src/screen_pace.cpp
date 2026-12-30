// Type de partie : classique, blitz ou Chess960, et temps de chaque joueur.
#include "screens.hpp"
#include "widgets.hpp"

#include <cmath>
#include <iterator>

namespace {


constexpr int Minutes[] = {0, 3, 5, 10, 20, 30};
constexpr std::pair<int, int> Blitz[] = {{3, 0}, {3, 2}, {5, 0}, {5, 3}};  // minutes, secondes par coup
static_assert(std::size(Minutes) == ClockChoices && std::size(Blitz) == BlitzChoices);

std::string minutesText(int minutes, int increment) {
    if (minutes == 0) return tr("Temps illimité");
    if (increment == 0) return say("{0} min", {std::to_string(minutes)});
    return say("{0} min + {1} s", {std::to_string(minutes), std::to_string(increment)});
}

class PaceScreen : public Screen {
public:
    explicit PaceScreen(Pace& pace) : pace_(pace) { focus_.id = pace.mode; }

    void update(App& app, const Input& input) override {
        if (input.action == Action::Back || input.action == Action::Plus) return app.pop();
        const int chosen = focus_.update(app, input);
        if (chosen < 0) return;
        if (chosen == Done) return app.pop();
        if (chosen >= Times) (pace_.mode == Pace::Blitz ? pace_.blitz : pace_.clock) = chosen - Times;
        else pace_.mode = chosen;
        app.settings.save();
    }

    void drawTall(App& app) {
        const Theme& t = app.theme();
        title(app, "Type de partie");
        static const char* const details[3] = {"Les règles habituelles, avec ou sans pendule.", "3 ou 5 minutes chacun, avec ou sans temps ajouté.", "Les pièces du premier rang sont mélangées au départ."};
        static const char* const names[3] = {"Classique", "Blitz", "Chess960"};
        const bool blitz = pace_.mode == Pace::Blitz;
        const int count = blitz ? BlitzChoices : ClockChoices, rows = blitz ? 2 : 3;
        const int go = bottomButtonTop(), notes = go - 78, times = notes - rows * 72 - 6, step = std::min(236, (times - 46 - Content.y) / 3);
        for (int i = 0; i < 3; ++i) {
            const SDL_Rect rect{16, Content.y + i * step, ScreenWidth - 32, step - 8}, face{16, rect.y, step + 20, step - 8};
            const bool on = pace_.mode == i;
            const SDL_Color ink = tile(app, rect, on ? t.accent : t.card);
            drawMode(app, i, face);
            const int x = face.x + face.w + 18, room = rect.x + rect.w - 14 - x;
            app.gfx.middle(names[i], x, rect.y + rect.h / 2 - 34, 40, ink, Align::Left, Title, room);
            app.gfx.paragraph(details[i], x, rect.y + rect.h / 2 - 8, room, 19, ink, 76);
            app.zone(rect, i);
        }
        app.gfx.middle("Temps par joueur", 16, times - 22, 22, t.onBack, Align::Left, Bold, 400);
        for (int i = 0; i < count; ++i) {
            const SDL_Rect rect{16 + i % 2 * 267, times + i / 2 * 72, 261, 66};
            const bool on = (blitz ? pace_.blitz : pace_.clock) == i;
            const SDL_Color ink = tile(app, rect, on ? t.accent : t.deep);
            app.gfx.middle(blitz ? minutesText(Blitz[i].first, Blitz[i].second) : minutesText(Minutes[i], 0), rect.x + rect.w / 2, rect.y + 33, 34, ink, Align::Center, Title, rect.w - 20);
            app.zone(rect, Times + i);
        }
        app.gfx.paragraph(explain(), 16, notes + 8, ScreenWidth - 32, 19, t.onBack, 66);
        bottomButton(app, "Valider", Done);
        backButton(app);
    }

    std::string explain() const {
        GameSetup setup;
        setPace(setup, pace_);
        std::string text = tr(setup.seconds == 0 ? "Sans pendule : prenez tout votre temps." : "La pendule part au premier coup.");
        if (setup.increment > 0) text += " " + say("Chaque coup joué ajoute {0} secondes.", {std::to_string(setup.increment)});
        if (setup.chess960) text += " " + tr("Pour roquer, déplacez le roi sur sa tour.");
        return text;
    }

    void draw(App& app) override {
        if (tall()) return drawTall(app);
        const Theme& t = app.theme();
        title(app, "Type de partie");
        static const char* const details[3] = {
            "Les règles habituelles, avec ou sans pendule.",
            "3 ou 5 minutes chacun, avec ou sans temps ajouté.",
            "Les pièces du premier rang sont mélangées au départ.",
        };
        for (int i = 0; i < 3; ++i) {
            const SDL_Rect rect{26 + i * 412, 96, 404, 330}, caption{rect.x, 426, 404, 74}, whole{rect.x, 96, 404, 404};
            drawMode(app, i, rect);
            const bool on = pace_.mode == i;
            const SDL_Color ink = tile(app, caption, on ? t.accent : t.deep);
            app.gfx.paragraph(details[i], caption.x + 22, caption.y + 12, 360, 19, ink, 54);
            if (focus_.id == i) frame(app, whole);
            app.zone(whole, i);
        }

        const bool blitz = pace_.mode == Pace::Blitz;
        const int count = blitz ? BlitzChoices : ClockChoices, step = 824 / count;
        note(app, "Temps par joueur", 26, 523);
        for (int i = 0; i < count; ++i) {
            const SDL_Rect rect{26 + i * step, 544, step - 8, 74};
            const bool on = (blitz ? pace_.blitz : pace_.clock) == i;
            const SDL_Color ink = tile(app, rect, on ? t.accent : t.deep);
            const std::string label = blitz ? minutesText(Blitz[i].first, Blitz[i].second) : minutesText(Minutes[i], 0);
            if (!blitz && i == 0) drawEndless(app, rect, ink);
            else app.gfx.middle(label, rect.x + rect.w / 2, rect.y + 37, blitz ? 40 : 36, ink, Align::Center, Title, rect.w - 14);
            if (focus_.id == Times + i) frame(app, rect);
            app.zone(rect, Times + i);
        }
        const SDL_Rect done{850, 544, 404, 74};
        const SDL_Color ink = choice(app, done, focus_.id == Done);
        app.gfx.middle("Valider", done.x + 26, done.y + 37, 52, ink, Align::Left, Title, 300);
        key(app, "A", done.x + done.w - 45, done.y + 37, 19, t.deep, t.onDeep);
        app.zone(done, Done);

        note(app, explain(), 26, 643, 1228);
        footer(app, {{Action::Confirm, "Choisir"}, {Action::Back, "Retour"}});
    }

private:
    static constexpr int Times = 10, Done = 100;

    // Le chat las, le chat pressé, et le chat mélangé comme les pièces du Chess960.
    static void drawMode(App& app, int mode, const SDL_Rect& rect) {
        if (mode == 0) return catTile(app, rect, app.theme().stage, "chat/las", upper(tr("Classique")), Jaw::Flat);
        if (mode == 1) return catTile(app, rect, app.theme().accent, "chat/eff", upper(tr("Blitz")), Jaw::Grin, "signe/eclairs");
        app.gfx.fill(rect, ink::Cream);
        app.gfx.clip(&rect);
        const float view = rect.w / 264.0F, scale = view * 0.82F, x = rect.x + 50 * view, y = rect.y - 6 * view;
        app.gfx.cat("signe/960", x, y, scale, ink::Cream);
        const SDL_FRect mouth{x + 4 * scale, y + 194 * scale, 172 * scale, 62 * scale};  // la rangée du bas est décalée de 10
        app.gfx.mouth(mouth, Jaw::Grin, app.theme().jaw);
        app.gfx.teeth("960", mouth, Jaw::Grin, app.theme().teeth, 0.12F, 0.07F, 0.24F);
        app.gfx.clip(nullptr);
    }

    // Le signe infini, absent des polices.
    static void drawEndless(App& app, const SDL_Rect& rect, SDL_Color color) {
        const float x = rect.x + rect.w / 2.0F, y = rect.y + rect.h / 2.0F;
        constexpr int Steps = 48;
        for (int i = 0; i < Steps; ++i) {
            const auto point = [&](int k) {
                const float a = 6.2831853F * k / Steps, d = 1 + std::sin(a) * std::sin(a);
                return SDL_FPoint{x + 27 * std::cos(a) / d, y + 32 * std::sin(a) * std::cos(a) / d};
            };
            const SDL_FPoint from = point(i), to = point(i + 1);
            app.gfx.line(from.x, from.y, to.x, to.y, 7, color);
            app.gfx.circle(static_cast<int>(std::lround(from.x)), static_cast<int>(std::lround(from.y)), 3, color);
        }
    }

    Pace& pace_;  // dans les réglages, qui durent autant que l'application
    Focus focus_;
};

}  // namespace

void setPace(GameSetup& setup, const Pace& pace) {
    const bool blitz = pace.mode == Pace::Blitz;
    setup.seconds = 60 * (blitz ? Blitz[pace.blitz].first : Minutes[pace.clock]);
    setup.increment = blitz ? Blitz[pace.blitz].second : 0;
    setup.chess960 = pace.mode == Pace::Chess960;
}

void drawStart(App& app, GameSetup& setup) {
    setup.start = chess::initialPosition();
    if (!setup.chess960) return;
    // La position classique fait partie des 960, mais décevrait qui a choisi ce mode.
    do setup.startNumber = static_cast<int>(app.random() % 960); while (setup.startNumber == chess::StandardStart);
    setup.start = chess::chess960Position(setup.startNumber);
}

std::string paceText(const Pace& pace) {
    static const char* names[3] = {"Classique", "Blitz", "Chess960"};
    GameSetup setup;
    setPace(setup, pace);
    if (setup.seconds == 0) return say("{0}, sans pendule", {tr(names[pace.mode])});
    return tr(names[pace.mode]) + ", " + minutesText(setup.seconds / 60, setup.increment);
}

std::string shortPace(const Pace& pace) {
    GameSetup setup;
    setPace(setup, pace);
    if (setup.seconds > 0) return minutesText(setup.seconds / 60, setup.increment);
    return pace.mode == Pace::Chess960 ? "Chess960" : tr("Aucune");
}

void paceButton(App& app, const SDL_Rect& rect, const Pace& pace, bool focused, int id) {
    const Theme& t = app.theme();
    const SDL_Color ink = pick(app, rect, focused, t.deep);
    const int y = rect.y + rect.h / 2;
    const int width = app.gfx.middle("Changer", rect.x + rect.w - 28, y, 18, ink, Align::Right, Plain);
    key(app, "X", rect.x + rect.w - 28 - width - 30, y, 18, ink, focused ? t.accent : t.deep);
    app.gfx.middle(paceText(pace), rect.x + 28, y, 38, ink, Align::Left, Title, rect.w - width - 120);
    app.zone(rect, id);
}

std::unique_ptr<Screen> makePaceScreen(Pace& pace) { return std::make_unique<PaceScreen>(pace); }
