// Accueil, choix du bot, partie à deux, réglages et apparence.
#include "bots.hpp"
#include "openings.hpp"
#include "screens.hpp"
#include "setting_rows.hpp"
#include "widgets.hpp"

#include <cmath>
#include <algorithm>
#include <tuple>
#ifdef PAWS_WEB
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// Les vrais boutons de la page, posés sur ceux que l'app dessine : voir web/progression.js.
EM_JS(void, webButton, (const char* name, const char* label, int x, int y, int w, int h, int wide, int high), {
    Module.progression.pose(UTF8ToString(name), UTF8ToString(label), x, y, w, h, wide, high);
});
EM_JS(void, webWords, (const char* replace, const char* refuse), { Module.progression.dis(UTF8ToString(replace), UTF8ToString(refuse)); });
#else
void webButton(const char*, const char*, int, int, int, int, int, int) {}
void webWords(const char*, const char*) {}
#endif
#endif

namespace {

using chess::Color;
using chess::PieceType;

void startBotGame(App& app) {
    GameSetup setup;
    setup.opponent = app.settings.bot;
    chooseSide(app, setup, app.settings.botColor);
    setPace(setup, app.settings.botPace);
    drawStart(app, setup);
    resumeOr(app, setup, [&app, setup] { app.push(makeGameScreen(setup)); });
}

// Mode des tuiles « À deux » et « Entraînement ».
GameSetup hotseat() {
    GameSetup setup;
    setup.bot = false;
    return setup;
}

GameSetup training() {
    GameSetup setup;
    setup.training = true;
    return setup;
}

}  // namespace

void chooseSide(App& app, GameSetup& setup, int side) {
    setup.randomSide = side != 0 && side != 1;
    if (setup.randomSide) side = static_cast<int>(app.random() % 2);
    setup.human = side == 1 ? Color::Black : Color::White;
}

void randomBot(App& app) {
    // Parmi les grands joueurs s'il s'agit de l'un d'eux, à la même force.
    std::string other;
    do {
        if (isPlayerKey(app.settings.bot)) other = playerKey(famousPlayers()[app.random() % famousPlayers().size()].key, botByKey(app.settings.bot).elo);
        else other = bots()[app.random() % bots().size()].key;
    } while (other == app.settings.bot);
    app.settings.bot = other;
    app.settings.save();
}

void drawThing(App& app, const std::string& name, float x, float y, float s) {
    if (name == "accueil/monture") app.gfx.cat(name, x, y, s, app.theme().back);
    else if (name == "piece/wp") app.gfx.draw(name, x + 347 * s, y - 14 * s, 0.17F * s);
    else app.gfx.draw(name, x, y, s);
}

void greet(App& app, const std::string& bot, int delay) {
    app.audio.stop("v-");
    app.audio.play(voiceOf(bot), 1, 1, delay);
}

namespace {

// Ce que le grand chat porte, une chose par rubrique. Quand on en change, il secoue la tête : la sienne tombe, la suivante arrive d'en haut et rebondit.
// Ce que le chat fait quand on le touche : de combien il se déplace, en unités de son dessin.
struct Antics {
    float dip = 0, sway = 0;   // il s'enfonce, jusqu'à disparaître, il se dandine
    float thing = 0, spin = 0; // ce qu'il porte s'envole au-dessus de sa tête et tourne
    bool laughing = false;     // les yeux rieurs
};

class Costume {
public:
    // Le chat, sa tenue, puis ce que face() dessine dessus ; (x, y, s) comme pour Gfx::cat. Renvoie s'il porte ses lunettes.
    template <class Face> void draw(App& app, const std::string& wanted, float x, float y, float s, Face&& face, const Antics& antics = {}) {
        const Uint32 now = app.now();
        if (app.motion.fresh(frame_)) worn_ = wanted, wornAt_ = 0, falls_.clear();
        else if (worn_ != wanted) {
            // À peine arrivé, l'objet n'a pas le temps de tomber.
            if (!worn_.empty() && (wornAt_ == 0 || now - wornAt_ > 200)) falls_.push_back({worn_, now});
            worn_ = wanted;
            wornAt_ = std::max<Uint32>(1, now);
        }
        const float since = wornAt_ == 0 ? 9.0F : (now - wornAt_) / 1000.0F;
        const float hit = since - Hit, dent = hit > 0 && !worn_.empty() ? std::sin(hit * 21) * std::exp(-hit * 9) : 0;
        const float shake = since < 0.3F ? std::sin(since * 40) * 9 * (1 - since / 0.3F) : 0;
        const float cx = x + (shake + antics.sway) * s, cy = y + (std::max(-6.0F, dent * 20) + antics.dip) * s;
        const Gfx::Squashed body(app.gfx, {cx + 432 * s, cy + 740 * s}, 1, 1 + app.gesture().y + (app.asleep() ? 0.006F * std::sin(now * 0.0022F) : 0));  // endormi, il respire
        const bool glasses = worn_ == "accueil/monture";
        app.gfx.cat(antics.laughing ? glasses ? "accueil/rire-lunettes" : "accueil/rire" : glasses ? "accueil/lunettes" : "accueil/normal", cx, cy, s, app.theme().back, !antics.laughing && app.eyesShut());
        face(cx, cy);
        if (!worn_.empty()) {
            const float up = cy - ((1 - landing(since)) * 330 + antics.thing) * s;
            const Look look = lookOf(worn_);
            if (antics.spin != 0) {
                const Gfx::Spun spun(app.gfx, {cx + look.cx * s, up + look.cy * s}, look.spin < 0 ? -antics.spin : antics.spin);
                drawThing(app, worn_, cx, up, s);
            } else {
                drawThing(app, worn_, cx, up, s);
            }
        }
        for (const Fall& fall : falls_) {
            const float u = (now - fall.at) / 1000.0F;
            const Look look = lookOf(fall.name);
            const float dx = look.vx * u, dy = look.vy * u + 1500 * u * u;
            const Gfx::Spun spun(app.gfx, {x + (look.cx + dx) * s, y + (look.cy + dy) * s}, look.spin * u);
            drawThing(app, fall.name, x + dx * s, y + dy * s, s);
        }
        falls_.erase(std::remove_if(falls_.begin(), falls_.end(), [now](const Fall& fall) { return now - fall.at > 1000; }), falls_.end());
    }

private:
    static constexpr float Hit = 0.25F;
    struct Fall { std::string name; Uint32 at; };
    struct Look { float cx, cy, vx, vy, spin; };  // centre, vitesse de départ, degrés par seconde

    static Look lookOf(const std::string& name) {
        if (name == "accueil/monture") return {432, 290, 50, -340, -105};
        if (name == "accueil/bandeau") return {432, 190, 36, -300, 80};
        if (name == "accueil/casquette") return {432, 120, -130, -520, -175};
        if (name == "accueil/couronne") return {432, 96, 120, -540, 210};
        if (name == "accueil/engrenage") return {432, 80, -150, -500, -340};
        return {432, 70, 150, -520, 290};
    }

    // Tombe d'un coup, rebondit une fois, posé en une demi-seconde.
    static float landing(float u) {
        const auto part = [u](float from, float to) { return std::clamp((u - from) / (to - from), 0.0F, 1.0F); };
        if (u < Hit) return part(0.05F, Hit) * part(0.05F, Hit);
        const float bounce = part(Hit, 0.47F);
        return 1 - 0.28F * bounce * (1 - bounce);
    }

    std::string worn_;
    Uint32 wornAt_ = 0, frame_ = 0;
    std::vector<Fall> falls_;
};

// Accueil : six familles, seule celle du curseur est dépliée ; le chat dit le choix.
class HomeScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (tall()) return updateTall(app, input);
        if (!Web && (input.action == Action::Plus || input.action == Action::Back)) {  // une page web se ferme avec son onglet
            app.ask("Quitter Paws and Pawns ?", "Vos réglages et votre progression sont enregistrés.",
                    {"Rester", "Quitter"}, [&app](int choice) { if (choice == 1) app.quit(); });
            return;
        }
        if (input.action == Action::Y) return app.push(makeProfileScreen());
        if (first_ || (focus_ == Resume && app.saved.latest() == nullptr)) focus_ = app.saved.latest() != nullptr ? Resume : BotGame;
        first_ = false;
        app.daily.plan(app, today());
        app.skills.update(app, 1);  // une partie par image : un long historique ne fige pas l'accueil
        const int before = focus_;
        if (input.action == Action::Up || input.action == Action::Down) focus_ = beside(focus_, input.action == Action::Down ? 1 : -1, app.saved.latest() != nullptr);
        if (focus_ != before) moved(app);
        if (input.tapped) {
            const int id = app.hit(input.x, input.y);
            if (id == CatId) {
                pet(app, focus_);
            } else if (id >= FamilyId) {
                // Une famille fermée se déplie ; celles d'une seule entrée s'ouvrent.
                const Family& family = families()[id - FamilyId];
                focus_ = family.entries.front();
                if (family.entries.size() == 1) open(app, focus_);
                else moved(app);
            } else if (id >= 0) {
                focus_ = id;
                open(app, id);
            }
            return;
        }
        if (input.action == Action::Confirm) open(app, focus_);
    }

    void resumed(App& app) override {
        if (app.saved.latest() == nullptr && focus_ == Resume) focus_ = BotGame;
    }

    void draw(App& app) override {
        if (tall()) return drawTall(app);
        const Theme& t = app.theme();
        const SavedGame* waiting = app.saved.latest();
        const int focus = first_ ? (waiting != nullptr ? Resume : BotGame) : focus_ == Resume && waiting == nullptr ? BotGame : focus_;
        drawCat(app, focus);
        app.zone({0, 0, Side, ScreenHeight}, CatId);

        const SDL_Color ink = tile(app, {Side, 0, ScreenWidth - Side, ScreenHeight}, t.card);
        app.gfx.image("logo", {892, 18, 54, 54});
        app.gfx.middle("Paws and Pawns", 960, 45, 38, ink, Align::Left, Title, 300);
        int y = 92;
        std::vector<int>& cuts = app.pose.cuts;
        if (waiting != nullptr) {
            // Le bandeau s'ouvre et se referme au rythme des familles.
            const SDL_Rect shown{Side, y, ScreenWidth - Side, static_cast<int>(std::lround(app.motion.glide("attente", focus == Resume ? 132 : 66, Fold)))};
            cuts.push_back(y);
            app.gfx.clip(&shown);
            y = drawWaiting(app, *waiting, y, focus == Resume);
            app.gfx.clip(nullptr);
        }
        const bool tight = waiting != nullptr && focus != Resume;
        const int closed = waiting == nullptr ? 54 : tight ? 46 : 58, size = tight ? 38 : 46;
        for (int f = 0; f < static_cast<int>(families().size()); ++f) {
            const Family& family = families()[f];
            const int count = static_cast<int>(family.entries.size());
            const bool on = std::find(family.entries.begin(), family.entries.end(), focus) != family.entries.end();
            const std::string left = family.entries.front() == Today ? remaining(app) : std::string{};
            // Tout glisse ensemble : une famille se referme pendant que l'autre se déplie.
            const std::string name = "famille" + std::to_string(f);
            const int at = static_cast<int>(std::lround(app.motion.glide(name, static_cast<float>(y), Fold)));
            cuts.push_back(at);
            const int step = tight ? 41 : 45, head = tight ? 66 : 84;
            if (!on) {
                const SDL_Rect row{Side, y, ScreenWidth - Side, closed};
                const int height = static_cast<int>(std::lround(app.motion.glide(name + "h", static_cast<float>(closed), Fold)));
                // Encore dépliée, elle se replie sur ses entrées en rejoignant la couleur des autres.
                const float open = std::clamp((height - closed) / static_cast<float>(head + (count > 1 ? count * step + 14 : 0) - closed), 0.0F, 1.0F);
                const SDL_Color ground = mix(t.card, t.deep, open), word = mix(ink, t.onDeep, open);
                if (open > 0) {
                    const SDL_Rect shown{Side, at, row.w, height};
                    app.gfx.fill(shown, ground);
                    app.gfx.clip(&shown);
                    for (int i = 0; i < count && count > 1; ++i) {
                        app.gfx.middle(entries()[family.entries[static_cast<std::size_t>(i)]], 892, at + head + i * step + step / 2, 25, mix(ground, t.onDeep, open), Align::Left, Bold, 360);
                    }
                }
                app.gfx.middle(family.name, 892, at + closed / 2, size, word, Align::Left, Title, left.empty() ? 360 : 262);
                if (!left.empty()) app.gfx.middle(left, 1252, at + closed / 2, 17, mix(t.muted, t.soft, open), Align::Right, Plain, 90);
                if (open > 0) app.gfx.clip(nullptr);
                app.zone(row, FamilyId + f);
                y += closed;
                continue;
            }
            const SDL_Rect panel{Side, y, ScreenWidth - Side, head + (count > 1 ? count * step + 14 : 0)};
            const SDL_Rect shown{Side, at, panel.w, static_cast<int>(std::lround(app.motion.glide(name + "h", static_cast<float>(panel.h), Fold)))};
            const SDL_Color light = tile(app, shown, t.deep);
            app.gfx.clip(&shown);
            app.gfx.middle(family.name, 892, at + head / 2, tight ? 54 : 66, light, Align::Left, Title, left.empty() ? 360 : 268);
            if (!left.empty()) app.gfx.middle(left, 1252, at + head / 2, 17, t.soft, Align::Right, Plain, 84);
            if (count == 1) app.zone(panel, family.entries.front());
            // Ses entrées arrivent l'une après l'autre, depuis la droite.
            if (app.motion.fresh(foldFrame_)) unfolded_ = f, unfoldedAt_ = 0;
            else if (unfolded_ != f) unfolded_ = f, unfoldedAt_ = std::max<Uint32>(1, app.now());
            const auto late = [&](int i) { return unfoldedAt_ == 0 ? 0 : static_cast<int>(std::lround(150 * (1 - Motion::ease((static_cast<float>(app.now() - unfoldedAt_) - 60 - i * 55) / 260)))); };
            for (int i = 0; i < count && count > 1; ++i) {
                const int id = family.entries[static_cast<std::size_t>(i)];
                const SDL_Rect row{Side, at + head + i * step, ScreenWidth - Side, step};
                const SDL_Color word = pick(app, row, id == focus, t.deep);
                const std::string due = waitingFor(app, id);
                const int room = due.empty() ? 360 : 360 - app.gfx.textWidth(due, 17) - 16;
                app.gfx.middle(entries()[id], 892 + late(i), row.y + step / 2, 25, word, Align::Left, Bold, room);
                if (!due.empty()) app.gfx.middle(due, 1252, row.y + step / 2, 17, id == focus ? word : t.soft, Align::Right, Plain);
                app.zone(row, id);
            }
            app.gfx.clip(nullptr);
            y += panel.h + 8;
        }
        cuts.push_back(656);
        if (!Web) hints(app, {892, 672, 372, 28}, {{Action::Confirm, "Choisir"}, {Action::Y, "Profil"}, {Action::Plus, "Quitter"}}, ink);
    }

private:
    enum Entry { Resume, BotGame, TwoPlayers, OnlineGame, Practise, Puzzles, Courses, Openings, ChessCom, Settings, Today, Finals, Profile, Rewards, Abilities,
                 FamousGames, DailyPuzzle, RandomPuzzle, MyGames };  // les quatre dernières : accueil vertical

    // --- À la verticale : cinq rubriques, choisies dans la barre du bas ; le chat dit laquelle.
    static constexpr int TabId = 200, TabCount = 5, CatId = 210;

    void updateTall(App& app, const Input& input) {
        app.daily.plan(app, today());
        app.skills.update(app, 1);
        if (!input.tapped) return;
        const int id = app.hit(input.x, input.y);
        if (id >= TabId && id < TabId + TabCount) {
            if (tab_ == id - TabId) return;
            left_ = tab_;
            tab_ = id - TabId;
            tabAt_ = app.now();
            app.audio.play("cran");
            app.audio.stop("entree-");
            static constexpr int sounds[TabCount] = {BotGame, Practise, Courses, ChessCom, -1};
            if (sounds[tab_] >= 0) app.audio.play("entree-" + std::to_string(sounds[tab_]), 1, 1, 200);
        } else if (id == CatId) {
            pet(app, tab_);
        } else if (id == FamousGames) {
            app.push(makeFamousGamesScreen());
        } else if (id == DailyPuzzle) {
            app.push(makePuzzleScreen(PuzzleSource::ChessComDaily, ""));
        } else if (id == RandomPuzzle) {
            app.push(makePuzzleScreen(PuzzleSource::ChessComRandom, ""));
        } else if (id == MyGames) {
            app.push(makeHistoryScreen());
        } else if (id >= 0) {
            focus_ = id;
            open(app, id);
        }
    }

    void drawTall(App& app) {
        const Theme& t = app.theme();
        const int bar = ScreenHeight - SafeBottom - 88;
        const bool waiting = app.saved.latest() != nullptr;  // la place du bandeau « Reprendre » ne change pas d'une rubrique à l'autre
        // Le chat aussi grand que possible, puis les tuiles se partagent le reste.
        const int least = 306 + (waiting ? 88 : 0);
        const float scale = std::clamp((bar - least - Notch - 20) / 700.0F, 0.36F, ScreenWidth / 864.0F);
        const int y = std::max(Notch + 20 + static_cast<int>(700 * scale), bar - 548 - (waiting ? 60 : 0));
        // Une notification s'ouvre : le chat se fait petit, les tuiles ne bougent pas.
        const float size = std::min(scale, (y - SafeTop - 20) / 700.0F);
        drawTallCat(app, y - 18 - 692 * size, size);
        // Les tuiles suivent la barre du bas : elles sortent du côté que l'on quitte, une rangée après l'autre.
        const Uint32 since = app.now() - tabAt_;
        const bool moving = tabAt_ != 0 && !app.motion.still && since < 420;
        const int way = tab_ > left_ ? 1 : -1;
        const auto rest = [&](int row) { return moving ? static_cast<int>(std::lround(way * ScreenWidth * (1 - Motion::ease((static_cast<float>(since) - row * 45) / 320)))) : 0; };
        const int shift[3] = {rest(0), rest(1), rest(2)};
        if (moving) {
            const SDL_Rect area{0, y, ScreenWidth, bar - y};
            const Gfx::Clipped clipped(app.gfx, area);
            app.gfx.fill(area, t.deep);
            const int before[3] = {shift[0] - way * ScreenWidth, shift[1] - way * ScreenWidth, shift[2] - way * ScreenWidth};
            drawTab(app, left_, y, bar, before, false);
            drawTab(app, tab_, y, bar, shift, true);
        } else {
            drawTab(app, tab_, y, bar, shift, true);
        }
        drawBar(app, bar);
    }

    // Les tuiles d'une rubrique, chaque rangée décalée de shift ; live : on peut les toucher.
    void drawTab(App& app, int tab, int y, int bar, const int shift[3], bool live) {
        const Theme& t = app.theme();
        if (const SavedGame* game = tab == 0 ? app.saved.latest() : nullptr) y = drawTallWaiting(app, *game, y, shift[0], live);
        const auto tile = [&](const BigTile& one, int id) { bigTile(app, one, live ? id : -1); };
        const int half = (bar - y) / 2, low = y + half, rest = bar - low, third = ScreenWidth / 3;
        const SDL_Rect wide{shift[1], y, ScreenWidth, half}, left{shift[2], low, ScreenWidth / 2, rest}, right{shift[2] + ScreenWidth / 2, low, ScreenWidth / 2, rest};
        const auto column = [&](int i) { return SDL_Rect{shift[2] + third * i, low, i == 2 ? ScreenWidth - 2 * third : third, rest}; };
        switch (tab) {
            case 0: {
                bigTile(app, {wide, t.accent, tr("Contre un bot"), tr("18 chats, de 250 à 3000"), "", waitingFor(app, BotGame), false, 208}, BotGame);
                {
                    const Gfx::Clipped clipped(app.gfx, wide);
                    // Trois bustes côte à côte, sans se couvrir, à droite du texte.
                    const float size = std::min(0.53F, half / 250.0F), step = 190 * size;
                    float x = wide.x + ScreenWidth - 10 - 192 * size - 2 * step;
                    for (const char* bot : {"bot/hugo", "bot/zoe", "bot/basile"}) app.gfx.draw(bot, x, y + half - 208 * size, size), x += step;
                }
                bigTile(app, {left, t.dark, tr("À deux"), tr("Sur cet écran"), "camp/deux", waitingFor(app, TwoPlayers)}, TwoPlayers);
                bigTile(app, {right, t.stage, tr("En ligne"), tr("Avec Lichess"), "chat/loin"}, OnlineGame);
                break;
            }
            case 1:
                bigTile(app, {wide, t.accent, tr("Séance du jour"), app.daily.finished() ? tr("Terminée, à demain !") : say("{0} petites étapes", {std::to_string(app.daily.steps.size())}) + ", " + remaining(app), "chat/fier"}, Today);
                bigTile(app, {column(0), t.dark, tr("Entraînement"), "", "chat/base", waitingFor(app, Practise), true}, Practise);
                bigTile(app, {column(1), t.card, tr("Problèmes"), "", "chat/dou", waitingFor(app, Puzzles), true}, Puzzles);
                bigTile(app, {column(2), t.stage, tr("Finales"), "", "chat/las", {}, true}, Finals);
                break;
            case 2:
                bigTile(app, {wide, t.accent, tr("Leçons"), tr("Depuis la marche des pièces, sans rien connaître"), "chat/lun"}, Courses);
                bigTile(app, {left, t.dark, tr("Ouvertures"), tr("Coup par coup"), "chat/vus", waitingFor(app, Openings)}, Openings);
                bigTile(app, {right, t.stage, tr("Parties célèbres"), tr("À deviner"), "chat/fier"}, FamousGames);
                break;
            case 3:
                bigTile(app, {wide, t.accent, tr("Vos parties"), tr("Avec leur bilan. Votre pseudo suffit, sans mot de passe."), "chat/bas"}, ChessCom);
                bigTile(app, {left, t.dark, tr("Problème du jour"), "", "chat/dou"}, DailyPuzzle);
                bigTile(app, {right, t.stage, tr("Au hasard"), tr("Un problème"), "camp/hasard"}, RandomPuzzle);
                break;
            default:
                bigTile(app, {wide, t.accent, tr("Mon profil"), tr("Vos succès, vos compétences, vos parties"), "chat/fier"}, Profile);
                bigTile(app, {column(0), t.dark, tr("Succès"), "", "chat/joi", {}, true}, Rewards);
                bigTile(app, {column(1), t.card, tr("Compétences"), "", "chat/base", {}, true}, Abilities);
                bigTile(app, {column(2), t.stage, tr("Réglages"), "", "chat/calme", {}, true}, Settings);
                break;
        }
    }

    void drawBar(App& app, int top) const {
        const Theme& t = app.theme();
        static const char* names[TabCount] = {"Jouer", "Progresser", "Apprendre", "Chess.com", "Profil"};
        const int w = ScreenWidth / TabCount;
        app.gfx.fill({0, top, ScreenWidth, ScreenHeight - top}, t.deep);
        // Le trait glisse vers la rubrique choisie, et son dessin fait un petit bond.
        app.gfx.fill({static_cast<int>(std::lround(app.motion.glide("rubrique", static_cast<float>(tab_ * w), 260))), top, w, 6}, t.accent);
        const float hop = tabAt_ == 0 || app.motion.still ? 1 : std::min(1.0F, (app.now() - tabAt_) / 260.0F);
        for (int i = 0; i < TabCount; ++i) {
            const SDL_Color ink = i == tab_ ? t.accent : t.onDeep;
            const int cx = i * w + w / 2, cy = top + 34 - (i == tab_ ? static_cast<int>(std::lround(9 * std::sin(3.1416F * hop))) : 0);
            if (i == 0) app.gfx.tinted("piece/bn", {cx - 24, cy - 24, 48, 48}, ink, t.deep);
            if (i == 1) app.gfx.tinted("signe/dif3", {cx - 34, cy - 20, 68, 40}, ink, t.deep);
            if (i == 2) {
                for (int k : {-1, 1}) app.gfx.circle(cx + k * 16, cy, 16, ink), app.gfx.circle(cx + k * 16, cy, 11, t.deep);
                app.gfx.fill({cx - 3, cy - 3, 6, 5}, ink);
            }
            if (i == 3) app.gfx.tinted("piece/bp", {cx - 24, cy - 24, 48, 48}, ink, t.deep);
            if (i == 4) {
                app.gfx.triangle({cx - 19.0F, cy - 22.0F}, {cx - 19.0F, cy + 2.0F}, {cx - 1.0F, cy - 10.0F}, ink);
                app.gfx.triangle({cx + 19.0F, cy - 22.0F}, {cx + 19.0F, cy + 2.0F}, {cx + 1.0F, cy - 10.0F}, ink);
                app.gfx.round({cx - 19, cy - 11, 38, 31}, 4, ink);
                for (int k : {-1, 1}) app.gfx.circle(cx + k * 8, cy + 2, 5, t.deep);
            }
            app.gfx.middle(names[i], cx, top + 72, 18, ink, Align::Center, Bold, w - 4);
            app.zone({i * w, top, w, ScreenHeight - top}, TabId + i);
        }
    }

    void drawTallCat(App& app, float y, float s) {
        const Theme& t = app.theme();
        const float x = (ScreenWidth - 864 * s) / 2;
        app.zone({static_cast<int>(x), static_cast<int>(y), static_cast<int>(864 * s), static_cast<int>(692 * s)}, CatId);
        static const char* things[TabCount] = {"piece/wp", "accueil/bandeau", "accueil/monture", "accueil/casquette", "accueil/couronne"};
        static const char* words[TabCount] = {"Jouer", "Progresser", "Apprendre", "Chess.com", "Profil"};
        const float open = app.motion.turn(said_, saying(app, tab_)) * bite(app);
        const std::string word = upper(tr(said_.shown >= Spoken ? spoken(said_.shown) : words[said_.shown]));
        const Jaw jaw = said_.shown == 2 ? Jaw::Flat : Jaw::Grin;
        const bool grin = jaw == Jaw::Grin;
        const float bend = grin ? 0.2F : 0.12F;
        costume_.draw(app, things[tab_], x, y, s, [&](float cx, float cy) {
            const SDL_FRect mouth{cx + 82 * s, cy + (grin ? 414 : 446) * s, 700 * s, (grin ? 278 : 226) * s};
            const Gfx::Squashed squashed(app.gfx, {cx + 432 * s, mouth.y + mouth.h * 0.35F}, 0.75F + 0.25F * open, 0.2F + 0.8F * open);
            app.gfx.mouth(mouth, jaw, t.jaw, bend);
            app.gfx.teeth(word, mouth, jaw, t.teeth, bend, grin ? 0.05F : 0.075F, letters(word) < 7 ? 0.13F : 0.06F);
        }, antics(app, tab_));
    }

    static int drawTallWaiting(App& app, const SavedGame& game, int y, int x, bool live) {
        const Theme& t = app.theme();
        const GameSetup& setup = game.setup;
        constexpr int Size = 88;
        const SDL_Rect band{x, y, ScreenWidth, Size}, face{x, y, Size, Size};
        app.gfx.fill(band, t.deep);
        if (setup.bot) avatar(app, setup.opponent, face, groundOf(app, setup.opponent));
        else {
            app.gfx.fill(face, t.accent);
            const Gfx::Clipped clipped(app.gfx, face);
            app.gfx.cat(setup.training ? "chat/vus" : "camp/deux", face.x + 16 * Size / 232.0F, face.y, Size / 232.0F, t.accent);
        }
        const std::string what = setup.bot ? say("Contre {0}", {botByKey(setup.opponent).name}) : tr(setup.training ? "Entraînement" : "À deux");
        app.gfx.middle("Reprendre", x + 110, y + 32, 38, t.onDeep, Align::Left, Title, 380);
        app.gfx.middle(what + ", " + say("coup {0}", {std::to_string((game.record.size() + 1) / 2)}), x + 110, y + 64, 19, t.soft, Align::Left, Plain, 390);
        chevron(app, x + ScreenWidth - 32, y + Size / 2.0F, 10, t.onDeep);
        if (live) app.zone(band, Resume);
        return y + Size;
    }

    struct Family { const char* name; std::vector<int> entries; };
    static constexpr int Side = 864, FamilyId = 100, Fold = 230;

    static const std::vector<Family>& families() {
        static const std::vector<Family> list = {{"Jouer", {BotGame, TwoPlayers, OnlineGame}}, {"Séance du jour", {Today}}, {"Progresser", {Practise, Puzzles, Finals}},
                                                 {"Apprendre", {Courses, Openings}}, {"Chess.com", {ChessCom}}, {"Profil", {Profile, Rewards, Abilities}}, {"Réglages", {Settings}}};
        return list;
    }
    static const std::vector<const char*>& entries() {
        static const std::vector<const char*> list = {"Reprendre", "Contre un bot", "À deux", "En ligne", "Entraînement", "Problèmes", "Leçons", "Ouvertures", "Chess.com", "Réglages", "Séance du jour", "Finales", "Mon profil", "Succès", "Compétences"};
        return list;
    }

    // L'entrée voisine, dans l'ordre affiché ; la partie en attente est tout en haut.
    static int beside(int id, int step, bool waiting) {
        std::vector<int> order;
        if (waiting) order.push_back(Resume);
        for (const Family& family : families()) order.insert(order.end(), family.entries.begin(), family.entries.end());
        const int count = static_cast<int>(order.size()), at = static_cast<int>(std::find(order.begin(), order.end(), id) - order.begin());
        return order[static_cast<std::size_t>((at + step + count) % count)];
    }

    // Ce qui reste de la séance.
    static std::string remaining(const App& app) {
        return app.daily.finished() ? tr("terminée") : app.daily.minutes() > 0 ? say("{0} min", {std::to_string(app.daily.minutes())}) : std::string{};
    }

    // Chaque entrée a son bruit, une fois que le curseur s'y repose.
    void moved(App& app) const {
        app.audio.play("cran");
        app.audio.stop("entree-");
        // En attendant les leurs, la séance et les finales empruntent celui des leçons et des problèmes ; le profil n'en a pas.
        const int sound = focus_ == Today ? static_cast<int>(Courses) : focus_ == Finals ? static_cast<int>(Puzzles) : focus_;
        if (focus_ != Resume && focus_ < Profile) app.audio.play("entree-" + std::to_string(sound), 1, 1, 200);
    }

    static void open(App& app, int id) {
        app.audio.stop("entree-");
        app.audio.play("valide");
        // Là où un bot attend, c'est lui qui salue.
        if (id != Resume && id != BotGame && id != Practise) app.audio.play("miaou", 0.7F);
        switch (id) {
            case Resume: if (const SavedGame* waiting = app.saved.latest()) resumeGame(app, *waiting); break;
            case BotGame: resumeOr(app, GameSetup{}, [&app] { app.push(makeBotsScreen()); }); break;
            case TwoPlayers: resumeOr(app, hotseat(), [&app] { app.push(makeHotseatScreen()); }); break;
            case OnlineGame: app.push(makeLichessScreen()); break;
            case Practise: resumeOr(app, training(), [&app] { app.push(makeTrainingScreen()); }); break;
            case Puzzles: app.push(makePuzzlesScreen()); break;
            case Courses: app.push(makeCoursesScreen()); break;
            case Openings: app.push(makeOpeningsScreen()); break;
            case ChessCom: app.push(makeChessComScreen()); break;
            case Settings: app.push(makeSettingsScreen()); break;
            case Today: app.push(makeDailyScreen()); break;
            case Finals: app.push(makeEndgamesScreen()); break;
            case Profile: app.push(makeProfileScreen()); break;
            case Rewards: app.push(makeAchievementsScreen()); break;
            case Abilities: app.push(makeStrengthsScreen()); break;
            default: break;
        }
    }

    // Ce qui attend aujourd'hui, à droite de l'entrée.
    static std::string waitingFor(App& app, int id) {
        if ((id == BotGame && app.saved.at(SavedGames::Bot)) || (id == TwoPlayers && app.saved.at(SavedGames::Hotseat)) || (id == Practise && app.saved.at(SavedGames::Training))) return tr("à reprendre");
        const std::size_t due = id == Openings ? app.revisions.dueOpenings(today()).size() : id == Puzzles ? app.revisions.due(today()) : 0;
        return due == 0 ? std::string{} : say("{0} à revoir", {std::to_string(due)});
    }

    void drawCat(App& app, int wanted) {
        const Theme& t = app.theme();
        const float open = app.motion.turn(said_, saying(app, wanted)) * bite(app);
        const int focus = said_.shown;
        const Jaw jaw = focus == Courses ? Jaw::Flat : focus == Puzzles ? Jaw::Pout : Jaw::Grin;
        const bool grin = jaw == Jaw::Grin;
        const SDL_FRect mouth{82, grin ? 414.0F : jaw == Jaw::Pout ? 436.0F : 446.0F, 700, grin ? 278.0F : 226.0F};
        const float bend = grin ? 0.2F : 0.12F;
        app.pose.home = true;
        const std::string thing = thingOf(wanted);
        app.pose.glasses = thing == "accueil/monture";
        app.pose.worn = app.pose.glasses ? "" : thing;
        app.pose.mouth = mouth;
        const std::string word = upper(tr(focus >= Spoken ? spoken(focus) : focus == Today ? "Séance" : focus == Profile ? "Profil" : entries()[focus]));
        const SDL_Rect side{0, 0, Side, ScreenHeight};
        const Gfx::Clipped clipped(app.gfx, side);
        const float s = 1 - SafeTop / 740.0F;  // une notification s'ouvre : il se fait petit dessous
        costume_.draw(app, thing, 432 * (1 - s), static_cast<float>(SafeTop), s, [&](float cx, float cy) {
            const SDL_FRect moved{mouth.x * s + cx, mouth.y * s + cy, mouth.w * s, mouth.h * s};
            const Gfx::Squashed squashed(app.gfx, {432 * s + cx, moved.y + moved.h * 0.35F}, 0.75F + 0.25F * open, 0.2F + 0.8F * open);
            app.gfx.mouth(moved, jaw, t.jaw, bend);
            app.gfx.teeth(word, moved, jaw, t.teeth, bend, grin ? 0.05F : 0.075F, letters(word) < 7 ? 0.15F : grin ? 0.075F : 0.06F);
        }, antics(app, wanted));
    }

    // --- Toucher le chat : six réactions, l'une après l'autre, jamais deux fois la même de suite.
    enum Act { Meow, Jump, Laugh, Toss, Bite, Vanish, ActCount };
    static constexpr int Spoken = 1000;  // au-delà, ce qu'il dit n'est pas une entrée du menu

    void pet(App& app, int place) {
        if (acting(app, place) && app.now() - actAt_ < 450) return;  // des appuis répétés ne le coupent pas à chaque fois
        act_ = (act_ + 1) % (app.motion.still ? static_cast<int>(Toss) : static_cast<int>(ActCount));  // sans animations, il ne fait que parler
        actAt_ = std::max<Uint32>(1, app.now());
        actPlace_ = place;
        switch (act_) {
            case Meow: app.audio.play("miaou", 0.7F), app.feel(App::Mood::Happy); break;
            case Jump: app.audio.play("v-malo-surpris", 0.7F), app.feel(App::Mood::Startled); break;
            case Laugh: app.audio.play("v-malo-ricane", 0.7F), app.feel(App::Mood::Laughing); break;
            case Toss: app.audio.play("cabriole", 0.7F); break;
            case Bite: for (const int delay : {70, 330}) app.audio.play("croque", 0.8F, 1, delay); break;
            default: app.audio.play("bond", 0.7F); break;
        }
    }
    // Changer d'entrée le ramène à ce qu'il annonce.
    bool acting(const App& app, int place) const { return actAt_ != 0 && actPlace_ == place && app.now() - actAt_ < 2200; }
    float since(const App& app) const { return (app.now() - actAt_) / 1000.0F; }

    int saying(const App& app, int place) const { return acting(app, place) && act_ <= Laugh && since(app) < 1.1F ? Spoken + act_ : place; }
    static const char* spoken(int said) {
        static const char* const words[] = {"Miaou", "Oh", "Hihi"};
        return words[said - Spoken];
    }
    // Deux coups de dents.
    float bite(const App& app) const {
        if (actAt_ == 0 || act_ != Bite || app.motion.still || since(app) > 0.52F) return 1;
        return std::fabs(std::cos(since(app) / 0.26F * 3.14159265F));
    }
    Antics antics(const App& app, int place) const {
        Antics a;
        if (!acting(app, place) || app.motion.still) return a;
        const float pi = 3.14159265F, u = since(app);
        const auto arc = [&](float time) { return u < time ? std::sin(pi * u / time) : 0.0F; };
        switch (act_) {
            case Meow: a.thing = u < 0.7F ? 34 * std::fabs(std::sin(pi * u / 0.35F)) : 0; break;
            case Jump: a.thing = 130 * arc(0.56F); break;
            case Laugh:
                a.laughing = u < 1.1F;
                a.sway = a.laughing ? 13 * std::sin(u * pi * 9) * (1 - u / 1.1F) : 0;
                break;
            case Toss: {
                const float k = u / 0.75F, landed = u - 0.75F;
                if (k < 1) a.thing = 1040 * k * (1 - k), a.spin = 360 * k;
                else a.dip = std::max(-6.0F, 20 * std::sin(landed * 21) * std::exp(-landed * 9));
                break;
            }
            case Vanish: a.dip = 760 * (Motion::ease(u / 0.45F) - Motion::ease((u - 1.0F) / 0.45F)); break;  // tout entier, puis il remonte
            default: break;
        }
        return a;
    }

    // Une chose par famille : elle ne change pas d'une entrée à l'autre de la même.
    static std::string thingOf(int id) {
        switch (id) {
            case Today: case Practise: case Puzzles: case Finals: return "accueil/bandeau";
            case Courses: case Openings: return "accueil/monture";
            case ChessCom: return "accueil/casquette";
            case Profile: case Rewards: case Abilities: return "accueil/couronne";
            case Settings: return "accueil/engrenage";
            default: return "piece/wp";
        }
    }

    // La partie quittée en dernier. Renvoie l'ordonnée de la suite.
    static int drawWaiting(App& app, const SavedGame& game, int y, bool focused) {
        const Theme& t = app.theme();
        const GameSetup& setup = game.setup;
        const int size = focused ? 132 : 66;
        const SDL_Rect band{Side, y, ScreenWidth - Side, size}, face{Side, y, size, size};
        const SDL_Color ink = tile(app, band, t.deep);
        if (setup.bot) {
            avatar(app, setup.opponent, face, t.accent);
        } else {
            app.gfx.fill(face, t.accent);
            app.gfx.clip(&face);
            app.gfx.cat(setup.training ? "chat/vus" : "camp/deux", face.x + 16 * size / 232.0F, face.y, size / 232.0F, t.accent);
            app.gfx.clip(nullptr);
        }
        const int x = band.x + size + 20, room = ScreenWidth - 20 - x;
        const std::string what = setup.bot ? say("Contre {0}", {botByKey(setup.opponent).name}) : tr(setup.training ? "Entraînement" : "À deux");
        const std::string line = what + ", " + say("coup {0}", {std::to_string((game.record.size() + 1) / 2)});
        app.gfx.middle("Reprendre", x, y + (focused ? 52 : 22), focused ? 58 : 34, ink, Align::Left, Title, room);
        app.gfx.middle(line, x, y + (focused ? 92 : 47), focused ? 18 : 16, t.soft, Align::Left, Plain, room);
        app.zone(band, Resume);
        return y + size + (focused ? 26 : 10);
    }

    int focus_ = BotGame, tab_ = 0, left_ = 0, unfolded_ = 0;
    Uint32 tabAt_ = 0, unfoldedAt_ = 0, foldFrame_ = 0;
    Costume costume_;
    Motion::Turn<int> said_;  // l'entrée qu'il est en train de dire
    int act_ = -1, actPlace_ = 0;
    Uint32 actAt_ = 0;
    bool first_ = true;
};

class BotsScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        if (first_) {
            first_ = false;
            focus_.id = current(app);
        }
        if (const std::string voice = voiceOf(app.settings.bot); voice != greeted_) {
            greet(app, app.settings.bot, 220);
            greeted_ = voice;
        }
        if (input.action == Action::Y) {
            randomBot(app);
            first_ = true;  // le curseur rejoint le bot tiré
            return;
        }
        if (tall()) list_.update(input, listHeight(app));
        const int touched = tall() && input.tapped ? app.hit(input.x, input.y) : -1;
        if (input.action == Action::X || touched == PaceId) return app.push(makePaceScreen(app.settings.botPace));
        if (input.action == Action::Minus || touched == SideId) {
            app.audio.play("cran");
            app.settings.botColor = (app.settings.botColor + 1) % 3;
            app.settings.save();
            return;
        }
        const int chosen = tall() && !input.tapped ? -1 : focus_.update(app, input);  // un doigt qui défile ne choisit rien
        const bool other = input.action == Action::L || input.action == Action::R;
        if (other || (chosen >= TabId && chosen < TabId + 2)) return open(app, other ? !famous(app) : chosen == TabId + 1);
        if (focus_.id < count(app)) {
            app.settings.bot = famous(app) ? playerKey(famousPlayers()[focus_.id].key, botByKey(app.settings.bot).elo) : std::string(bots()[focus_.id].key);
        }
        if (chosen >= LevelId && chosen < LevelId + 4) app.settings.bot = playerKey(famousPlayers()[current(app)].key, PlayerLevels[chosen - LevelId]);
        // Au doigt, un portrait sélectionne ; à la manette, A lance la partie.
        const bool onBot = chosen >= 0 && chosen < count(app) && !input.tapped;
        if (chosen >= 0 || input.action == Action::Plus) app.settings.save();
        if (input.action == Action::Plus || chosen == Play || onBot) startBotGame(app);
    }

    void draw(App& app) override {
        if (tall()) return drawTall(app);
        const Theme& t = app.theme();
        app.gfx.middle("Qui sort ses griffes ?", 26, 46, 64, t.onBack, Align::Left, Title, 430);
        tabs(app, {"Bots", "Grands joueurs"}, famous(app) ? 1 : 0, {476, 24, 384, 44}, 28, TabId);
        if (famous(app)) drawPlayers(app);
        else drawBots(app);
        drawChosen(app, botByKey(app.settings.bot));
        static const char* sides[3] = {"Blancs", "Noirs", "Hasard"};
        footer(app, {{Action::X, paceText(app.settings.botPace)}, {Action::Minus, sides[app.settings.botColor]}, {Action::Y, "Au hasard"}, {Action::L, "Onglet"}, {Action::Back, "Retour"}}, 26, 830);
    }

private:
    static constexpr int TabId = 400, LevelId = 300, Play = 100, SideId = 500, PaceId = 501;

    // --- À la verticale : le damier défile, l'adversaire choisi reste en bas.
    static constexpr int CellW = 172, CellH = 184, CellGap = 6;

    static int listHeight(const App& app) { return famous(app) ? (count(app) + 2) / 3 * (CellH + CellGap) + 66 : static_cast<int>(botTiers().size()) * (CellH + 46); }

    void drawTall(App& app) {
        const Theme& t = app.theme();
        title(app, "Qui sort ses griffes ?");
        backButton(app);
        tabs(app, {"Bots", "Grands joueurs"}, famous(app) ? 1 : 0, {}, 36, TabId);
        const int go = bottomButtonTop(), panel = go - 224;
        list_.view = {0, Content.y, ScreenWidth, panel - Content.y};
        const int chosen = current(app), top = list_.view.y - static_cast<int>(list_.offset);
        if (seen_ != app.settings.bot) {  // le bot choisi est visible à l'ouverture
            if (seen_.empty() || famous(app) != isPlayerKey(seen_)) {
                // Juste assez pour voir toute sa rangée, calé sur un titre de catégorie.
                const int step = famous(app) ? CellH + CellGap : CellH + 46, end = (chosen / 3 + 1) * step + (famous(app) ? 66 : 0);
                const int rows = std::max(0, (end - list_.view.h + step - 1) / step);
                list_.offset = static_cast<float>(std::clamp(rows * step, 0, std::max(0, listHeight(app) - list_.view.h)));
            }
            seen_ = app.settings.bot;
        }
        {
            const Gfx::Clipped clipped(app.gfx, list_.view);
            int y = top;
            if (famous(app)) {
                const int level = botByKey(app.settings.bot).elo;
                for (int k = 0; k < 4; ++k) {
                    const SDL_Rect rect{16 + k * 133, y, 129, 60};
                    const SDL_Color ink = tile(app, rect, level == PlayerLevels[k] ? t.accent : t.card);
                    app.gfx.middle(std::to_string(PlayerLevels[k]), rect.x + rect.w / 2, y + 30, 32, ink, Align::Center, Title);
                    clippedZone(app, rect, list_.view, LevelId + k);
                }
                y += 66;
            }
            for (int i = 0; i < count(app); ++i) {
                const int row = i / 3, column = i % 3;
                int at = y + row * (CellH + CellGap);
                if (!famous(app)) {
                    at = y + row * (CellH + 46) + 40;
                    if (column == 0) {
                        app.gfx.middle(botTiers()[row], 20, at - 20, 32, t.onBack, Align::Left, Title, 300);
                        app.gfx.middle(say("{0} à {1}", {std::to_string(bots()[i].elo), std::to_string(bots()[i + 2].elo)}), ScreenWidth - 20, at - 19, 19, t.onBack, Align::Right, Plain, 200);
                    }
                }
                const SDL_Rect rect{16 + column * (CellW + CellGap), at, CellW, CellH};
                if (rect.y > list_.view.y + list_.view.h || rect.y + rect.h < list_.view.y) continue;
                drawTallCell(app, i, rect, i == chosen);
            }
        }
        list_.bar(app, listHeight(app));

        const BotProfile& bot = botByKey(app.settings.bot);
        app.gfx.fill({0, panel, ScreenWidth, go - panel}, t.deep);
        const int elo = app.gfx.middle(std::to_string(bot.elo), 24, panel + 40, 62, t.accent);
        const int x = 24 + elo + 18;
        app.gfx.middle(bot.name, x, panel + 27, 36, t.onDeep, Align::Left, Title, ScreenWidth - 24 - x);
        app.gfx.middle(bot.title, x, panel + 57, 19, t.soft, Align::Left, Bold, ScreenWidth - 24 - x);
        app.gfx.paragraph(bot.description, 24, panel + 78, ScreenWidth - 48, 20, t.onDeep, 56);
        static const char* sides[3] = {"Blancs", "Noirs", "Hasard"};
        const std::string values[2] = {tr(sides[app.settings.botColor]), shortPace(app.settings.botPace)};
        static const char* labels[2] = {"Votre couleur", "Pendule"};
        for (int i = 0; i < 2; ++i) {
            const SDL_Rect rect{16 + i * 267, panel + 142, 261, 70};
            const SDL_Color ink = tile(app, rect, t.raised);
            app.gfx.middle(labels[i], rect.x + 16, rect.y + 22, 17, t.soft, Align::Left, Plain, 200);
            app.gfx.middle(values[i], rect.x + 16, rect.y + 47, 22, ink, Align::Left, Bold, 204);
            chevron(app, rect.x + rect.w - 22, rect.y + 35, 8, ink);
            app.zone(rect, SideId + i);
        }
        bottomButton(app, say("Jouer contre {0}", {shortName(bot.name)}), Play);
    }

    void drawTallCell(App& app, int i, const SDL_Rect& rect, bool on) {
        const Theme& t = app.theme();
        const bool player = famous(app);
        const std::string key = player ? famousPlayers()[i].key : bots()[i].key, name = player ? tr(famousPlayers()[i].name) : std::string(bots()[i].name);
        const SDL_Color ground = (i / 3 + i % 3) % 2 == 0 ? t.light : t.dark;
        app.gfx.fill(rect, ground);
        {
            const Gfx::Clipped clipped(app.gfx, rect);
            // Le menton touche le bas de la case ; l'elo reste au-dessus des oreilles.
            const float s = player ? (on ? 0.55F : 0.60F) : on ? 0.49F : 0.55F;
            const std::string word = upper(shortName(name));
            talkingCat(app, "bot/" + key, rect.x + rect.w / 2.0F - 100 * s, rect.y + rect.h - (on ? 15 : 0) - 282 * s, s, ground, {word, Jaw::Grin, 204, 74, -1});
        }
        if (!player) {
            const int inset = on ? 18 : 10;
            app.gfx.middle(std::to_string(bots()[i].elo), rect.x + rect.w - inset, rect.y + inset + (on ? 7 : 9), 18, ink::Night, Align::Right, Bold);
            if (app.settings.beatenBots.count(key) > 0) medal(app, "meilleur", {rect.x + inset - 2, rect.y + inset - 4, 26, 26});
        }
        if (on) cursor(app, rect);
        clippedZone(app, rect, list_.view, i);
    }

    static bool famous(const App& app) { return isPlayerKey(app.settings.bot); }
    static int count(const App& app) { return static_cast<int>(famous(app) ? famousPlayers().size() : bots().size()); }

    static int current(const App& app) {
        const std::string& key = app.settings.bot;
        for (int i = 0; i < count(app); ++i) {
            if (key.substr(0, key.find('@')) == (famous(app) ? famousPlayers()[i].key : bots()[i].key)) return i;
        }
        return 0;
    }

    // Chaque onglet retrouve l'adversaire qu'on y avait choisi.
    void open(App& app, bool players) {
        if (players == famous(app)) return;
        std::swap(app.settings.bot, other_);
        if (app.settings.bot.empty()) app.settings.bot = players ? playerKey(famousPlayers()[0].key, PlayerLevels[1]) : std::string(bots()[0].key);
        app.settings.save();
        focus_.id = current(app);
    }

    // L'adversaire choisi, en grand, et ce qu'il aime.
    void drawChosen(App& app, const BotProfile& bot) {
        const Theme& t = app.theme();
        const std::string key = std::string(bot.key).substr(0, std::string(bot.key).find('@'));
        const int X = 866, W = ScreenWidth - X;
        // Le précédent plonge, le suivant surgit.
        const float up = app.motion.turn(portrait_, {key, bot.name});
        const SDL_Rect frame{X, 0, W, 474};
        {
            const Gfx::Clipped clipped(app.gfx, frame);
            app.gfx.fill(frame, groundOf(app, portrait_.shown.first));
            namedCat(app, portrait_.shown.first, portrait_.shown.second, {X, static_cast<int>(std::lround(474 * (1 - up))), W, 474}, groundOf(app, portrait_.shown.first), -5);
        }
        const SDL_Rect panel{X, 474, W, 182};
        const SDL_Color ink = tile(app, panel, t.deep);
        const int elo = app.gfx.middle(std::to_string(bot.elo), X + 24, 512, 58, t.accent);
        const int x = X + 24 + elo + 18, room = ScreenWidth - 20 - x;
        const int index = current(app);
        const std::string place = famous(app) ? tr(bot.title) : tr(botTiers()[index / 3]) + ", " + say("{0} sur {1}", {std::to_string(index % 3 + 1), "3"});
        app.gfx.middle(place, x, 492, 17, t.soft, Align::Left, Bold, room);
        app.gfx.paragraph(bot.description, x, 502, room, 17, ink, 58);
        static const char* names[4] = {"Attaque", "Défense", "Tactique", "Stratégie"};
        for (int k = 0; k < 4; ++k) {
            const int y = 576 + k * 22;
            app.gfx.middle(names[k], X + 24, y, 17, ink, Align::Left, Plain, 180);
            for (int j = 0; j < 5; ++j) app.gfx.fill({X + 236 + j * 31, y - 5, 26, 10}, j < bot.traits[k] ? t.accent : t.raised);
        }
        const SDL_Rect go{X, 656, W, 64};
        const SDL_Color word = pick(app, go, focus_.id == Play, t.action);
        app.gfx.middle("Jouer", X + W / 2, go.y + 32, 50, word, Align::Center);
        app.zone(go, Play);
    }

    void drawCell(App& app, int i, const std::string& key, const std::string& name, const SDL_Rect& rect) {
        const SDL_Color ground = (i / 3 + i % 3) % 2 == 0 || famous(app) ? app.theme().light : app.theme().dark;
        drawCell(app, i, key, name, rect, ground);
    }

    void drawCell(App& app, int i, const std::string& key, const std::string& name, const SDL_Rect& rect, SDL_Color ground) {
        const bool on = current(app) == i;
        app.gfx.round(rect, 0, ground);
        if (!on) {
            namedCat(app, key, name, rect, ground);
        } else {
            namedCat(app, key, name, {rect.x + 13, rect.y + 13, rect.w - 26, rect.h - 26}, ground, -52);
            cursor(app, rect);
        }
        app.zone(rect, i);
    }

    // Cadre sombre doublé d'ambre.
    static void cursor(App& app, const SDL_Rect& rect) {
        const Theme& t = app.theme();
        for (const auto& [inset, width, color] : {std::tuple{0, 8, t.deep}, {8, 5, t.accent}}) {
            const SDL_Rect r{rect.x + inset, rect.y + inset, rect.w - 2 * inset, rect.h - 2 * inset};
            app.gfx.fill({r.x, r.y, r.w, width}, color);
            app.gfx.fill({r.x, r.y + r.h - width, r.w, width}, color);
            app.gfx.fill({r.x, r.y, width, r.h}, color);
            app.gfx.fill({r.x + r.w - width, r.y, width, r.h}, color);
        }
    }

    void drawBots(App& app) {
        const Theme& t = app.theme();
        const int chosen = current(app);
        for (int tier = 0; tier < static_cast<int>(botTiers().size()); ++tier) {
            const int x = 26 + tier * 138;
            const bool on = tier == chosen / 3;
            const SDL_Color ink = on ? tile(app, {x, 82, 132, 52}, t.deep) : t.onBack;
            app.gfx.middle(botTiers()[tier], x + 66, 100, 20, ink, Align::Center, Bold, 124);
            app.gfx.middle(say("{0} à {1}", {std::to_string(bots()[tier * 3].elo), std::to_string(bots()[tier * 3 + 2].elo)}), x + 66, 121, 14,
                           on ? t.accent : t.onBack, Align::Center, Plain, 124);
        }
        for (int i = 0; i < static_cast<int>(bots().size()); ++i) {
            const BotProfile& bot = bots()[i];
            const SDL_Rect rect{26 + i / 3 * 138, 140 + i % 3 * 176, 132, 170};
            drawCell(app, i, bot.key, bot.name, rect);
            const int inset = i == chosen ? 18 : 7;
            app.gfx.middle(std::to_string(bot.elo), rect.x + rect.w - inset, rect.y + inset + 7, i == chosen ? 16 : 18, ink::Night, Align::Right, Bold);
            if (app.settings.beatenBots.count(bot.key) > 0) medal(app, "meilleur", {rect.x + inset - 2, rect.y + inset - 2, 24, 24});
        }
        const float x = 26.0F + chosen / 3 * 138 + 66;
        app.gfx.triangle({x - 12, 133}, {x + 12, 133}, {x, 146}, t.deep);
    }

    void drawPlayers(App& app) {
        const Theme& t = app.theme();
        app.gfx.middle("Des chats qui imitent leurs ouvertures et leur style, à la force que vous choisissez", 26, 92, 17, t.onBack, Align::Left, Plain, 826);
        for (int i = 0; i < static_cast<int>(famousPlayers().size()); ++i) {
            const SDL_Rect rect{26 + i % 6 * 138, 114 + i / 6 * 184, 132, 178};
            drawCell(app, i, famousPlayers()[i].key, tr(famousPlayers()[i].name), rect, (i % 6 + i / 6) % 2 == 0 ? t.light : t.dark);
        }
        const SDL_Rect box{578, 482, 270, 178};
        const SDL_Color ink = tile(app, box, t.deep);
        app.gfx.middle("Force", box.x + 18, box.y + 26, 18, t.soft, Align::Left, Plain, 230);
        const int level = botByKey(app.settings.bot).elo;
        for (int k = 0; k < 4; ++k) {
            const SDL_Rect rect{box.x + 18 + k % 2 * 122, box.y + 46 + k / 2 * 62, 112, 54};
            const bool on = level == PlayerLevels[k];
            const SDL_Color word = tile(app, rect, on ? t.accent : t.raised);
            app.gfx.middle(std::to_string(PlayerLevels[k]), rect.x + 56, rect.y + 27, 34, on ? word : ink, Align::Center);
            if (focus_.id == LevelId + k) frame(app, rect);
            app.zone(rect, LevelId + k);
        }
    }

    Focus focus_;
    bool first_ = true;
    std::string other_;    // l'adversaire choisi dans l'autre onglet
    Motion::Turn<std::pair<std::string, std::string>> portrait_;
    Flick list_;
    std::string seen_;
    std::string greeted_;  // la dernière voix entendue
};

class HotseatScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        const int chosen = focus_.update(app, input);
        if (input.action == Action::X || chosen == 400) return app.push(makePaceScreen(app.settings.hotseatPace));
        if (input.action == Action::Plus || chosen == 100) {
            GameSetup setup;
            setup.bot = false;
            setPace(setup, app.settings.hotseatPace);
            drawStart(app, setup);
            setup.autoRotate = app.settings.autoRotate;
            chooseSide(app, setup, app.settings.hotseatSide);
            setup.twoPads = !Web && app.settings.twoPads;
            if (setup.twoPads && !app.pairPads()) return app.toast("Il faut deux Joy-Con ou deux manettes. Sinon, choisissez Tactile");
            return app.replace(makeGameScreen(setup));
        }
        if (chosen < 0) return;
        if (chosen >= 300) app.settings.twoPads = chosen == 301;
        else if (chosen >= 200) app.settings.hotseatSide = chosen - 200;
        else app.settings.autoRotate = chosen == 1;
        app.settings.save();
    }

    // Les deux joueurs face à face, chacun tourné vers le sien.
    void drawTall(App& app) {
        const Theme& t = app.theme();
        const bool black = app.settings.hotseatSide == 1;
        const int go = bottomButtonTop(), choices = go - 392;
        const int half = choices / 2;
        const SDL_Rect high{0, 0, ScreenWidth, half}, low{0, half, ScreenWidth, choices - half};
        app.gfx.fill(high, app.theme().foe);
        app.gfx.fill(low, t.accent);
        const float scale = std::min(1.5F, (half - SafeTop / 2) / 205.0F), x = ScreenWidth / 2.0F - 100 * scale;
        {
            const Gfx::Clipped clipped(app.gfx, high);
            app.gfx.upsideDown(ScreenWidth / 2, half / 2);
            talkingCat(app, black ? "court/blanc-vus" : "court/vus", x, 8 - 71 * scale, scale, app.theme().foe, {tr("J2"), Jaw::Grin, 196, 66, 0.34F});
            app.gfx.upright();
        }
        {
            const Gfx::Clipped clipped(app.gfx, low);
            talkingCat(app, black ? "court/vus" : "court/blanc-vus", x, half + 8 - 71 * scale, scale, t.accent, {tr("J1"), Jaw::Grin, 196, 66, 0.34F});
        }
        app.gfx.fill({0, choices, ScreenWidth, ScreenHeight - choices}, t.back);
        static const char* names[2] = {"Plateau fixe", "Plateau tournant"};
        static const char* details[2] = {"Le joueur 1 reste en bas", "Il se tourne vers le joueur au trait"};
        for (int i = 0; i < 2; ++i) {
            const SDL_Rect rect{16 + i * 267, choices + 16, 261, 146};
            const SDL_Color ink = tile(app, rect, app.settings.autoRotate == (i == 1) ? t.accent : t.card);
            drawBoard(app, {rect.x + 12, rect.y + 13, 80, 80}, i == 1);
            app.gfx.paragraph(names[i], rect.x + 104, rect.y + 16, 150, 33, ink, 78, Align::Left, Title);
            app.gfx.middle(details[i], rect.x + 12, rect.y + 120, 17, ink, Align::Left, Plain, 240);
            app.zone(rect, i);
        }
        app.gfx.middle("Le joueur 1 a les", 16, choices + 190, 21, t.onBack, Align::Left, Bold, 400);
        for (int k = 0; k < 3; ++k) {
            const SDL_Rect rect{16 + k * 178, choices + 210, 172, 70};
            sideButton(app, rect, k, app.settings.hotseatSide == k, false);
            app.zone(rect, 200 + k);
        }
        paceButton(app, {16, choices + 296, ScreenWidth - 32, 80}, app.settings.hotseatPace, false, 400);
        bottomButton(app, "Commencer la partie", 100);
        backButton(app);
    }

    void draw(App& app) override {
        if (tall()) return drawTall(app);
        const Theme& t = app.theme();
        // Les deux joueurs face à face.
        const bool black = app.settings.hotseatSide == 1;
        app.gfx.fill({0, 0, 400, 360}, app.theme().foe);
        app.gfx.fill({0, 360, 400, 360}, t.accent);
        const SDL_Rect low{0, 360, 400, 360}, high{0, 0, 400, 360};
        constexpr float Scale = 1.66F, X = 200 - 100 * Scale, Y = 44 - 77 * Scale;
        app.gfx.clip(&high);
        app.gfx.upsideDown(200, 180);
        talkingCat(app, black ? "court/blanc-vus" : "court/vus", X, Y, Scale, app.theme().foe, {tr("J2"), Jaw::Grin, 196, 66, 0.34F});
        app.gfx.upright();
        app.gfx.clip(&low);
        talkingCat(app, black ? "court/vus" : "court/blanc-vus", X, 360 + Y, Scale, t.accent, {tr("J1"), Jaw::Grin, 196, 66, 0.34F});
        app.gfx.clip(nullptr);

        title(app, "Partie à deux", 424);
        static const char* names[2] = {"Plateau fixe", "Plateau tournant"};
        static const char* details[2] = {"Le joueur 1 reste en bas", "Il se tourne vers le joueur au trait"};
        for (int i = 0; i < 2; ++i) {
            const SDL_Rect rect{424 + i * 420, 104, 410, 196};
            const SDL_Color ink = choice(app, rect, app.settings.autoRotate == (i == 1));
            const SDL_Rect board{rect.x + 12, rect.y + 12, 172, 172};
            drawBoard(app, board, i == 1);
            const int name = app.gfx.paragraph(names[i], rect.x + 204, rect.y + 34, 190, 38, ink, 96, Align::Left, Title);
            app.gfx.paragraph(details[i], rect.x + 204, rect.y + 46 + name, 194, 18, ink, 66);
            if (focus_.id == i) frame(app, rect);
            app.zone(rect, i);
        }
        note(app, "Le joueur 1 a les", 424, 326, 400);
        for (int k = 0; k < 3; ++k) {
            const SDL_Rect rect = Web ? SDL_Rect{424 + k * 279, 344, 272, 92} : SDL_Rect{424 + k * 138, 344, 134, 92};
            sideButton(app, rect, k, app.settings.hotseatSide == k, focus_.id == 200 + k);
            app.zone(rect, 200 + k);
        }
        if (!Web) note(app, "Commandes", 844, 326, 400);
        static const char* controls[2] = {"Tactile", "2 Joy-Con"};
        for (int k = 0; k < 2 && !Web; ++k) {
            const SDL_Rect rect{844 + k * 207, 344, 203, 92};
            const SDL_Color ink = choice(app, rect, app.settings.twoPads == (k == 1));
            app.gfx.middle(controls[k], rect.x + rect.w / 2, rect.y + 46, 36, ink, Align::Center, Title, rect.w - 20);
            if (focus_.id == 300 + k) frame(app, rect);
            app.zone(rect, 300 + k);
        }
        paceButton(app, {424, 446, 830, 92}, app.settings.hotseatPace, focus_.id == 400, 400);
        const SDL_Rect go{424, 548, 830, 108};
        const SDL_Color ink = choice(app, go, focus_.id == 100);
        app.gfx.middle("Commencer la partie", go.x + 28, go.y + 42, 56, ink, Align::Left, Title, 700);
        app.gfx.middle(!Web && app.settings.twoPads ? "Un Joy-Con chacun, tenu de côté : le stick vise, le bouton de droite valide" : "Touchez une pièce puis sa case, ou faites-la glisser",
                       go.x + 28, go.y + 86, 18, ink, Align::Left, Plain, 700);
        key(app, "+", go.x + go.w - 54, go.y + 54, 26, t.deep, inkOn(app, t.deep));
        app.zone(go, 100);
        footer(app, {{Action::Confirm, "Choisir"}, {Action::X, "Type de partie"}, {Action::Plus, "Commencer"}, {Action::Back, "Retour"}}, 424);
    }

private:
    static void drawBoard(App& app, const SDL_Rect& rect, bool turned) {
        app.gfx.board({rect.x, rect.y, rect.w / 8 * 8, rect.w / 8 * 8});
        const int size = rect.w / 8;
        static const PieceType order[8] = {PieceType::Rook, PieceType::Knight, PieceType::Bishop, PieceType::Queen,
                                           PieceType::King, PieceType::Bishop, PieceType::Knight, PieceType::Rook};
        for (int file = 0; file < 8; ++file) {
            for (int row = 0; row < 4; ++row) {
                const bool top = row < 2;
                const PieceType type = row == 0 || row == 3 ? order[turned ? 7 - file : file] : PieceType::Pawn;
                app.gfx.piece({type, top == turned ? Color::White : Color::Black}, {rect.x + file * size, rect.y + (top ? row : row + 4) * size, size, size});
            }
        }
    }

    Focus focus_{100};
};

// Les réglages tiennent en deux onglets : L et R, ou le doigt, passent de l'un à l'autre.
constexpr int SettingsTab = 400;

bool changeTab(App& app, const Input& input, int chosen, int current) {
    const int wanted = input.action == Action::L ? 0 : input.action == Action::R ? 1 : chosen - SettingsTab;
    if (wanted != 0 && wanted != 1) return false;
    if (wanted != current) app.replace(wanted == 0 ? makeSettingsScreen() : makeAppearanceScreen());
    return true;
}

void drawTabs(App& app, int current) { tabs(app, {"Général", "Apparence"}, current, {844, 28, 410, 48}, 34, SettingsTab, Align::Right); }

class AppearanceScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        if (first_) {
            first_ = false;
            for (std::size_t i = 0; i < themes().size(); ++i) if (app.settings.theme == themes()[i].key) focus_.id = static_cast<int>(i);
        }
        if (tall()) list_.update(input, height_);
        const int chosen = tall() && !input.tapped ? -1 : focus_.update(app, input);
        if (changeTab(app, input, chosen, 1) || chosen < 0) return;
        Settings& s = app.settings;
        if (chosen < 100) {
            return setting::wear(app, themes()[chosen]);
        } else if (chosen < 200) {
            s.board = boardStyles()[chosen - 100].key;
        } else if (chosen < 300) {
            s.pieces = pieceSets()[chosen - 200].key;
        } else {
            return cycleSkin(app);
        }
        // Un skin de la carte SD remplacerait ce choix : on l'enlève.
        if (chosen >= 100 && !app.skins->activePack().empty()) {
            std::string error;
            if (!app.skins->setActivePack("", error)) app.toast(error);
        }
        app.applySkin();
        if (!s.save()) app.toast("Enregistrement des réglages impossible");
    }

    // Le plateau et les pièces choisis en haut, puis tout ce qu'on peut changer.
    void drawTall(App& app) {
        const Theme& t = app.theme();
        title(app, "Réglages");
        backButton(app);
        drawTabs(app, 1);
        const int bottom = ScreenHeight, size = ScreenWidth / 8;
        const SDL_Rect strip{0, Content.y, ScreenWidth, 2 * size};
        {
            const Gfx::Clipped clipped(app.gfx, strip);
            app.gfx.board({0, strip.y, ScreenWidth, ScreenWidth});
            static constexpr PieceType order[8] = {PieceType::Rook, PieceType::Knight, PieceType::Bishop, PieceType::Queen, PieceType::King, PieceType::Pawn, PieceType::Pawn, PieceType::Pawn};
            for (int i = 0; i < 8; ++i) for (int row = 0; row < 2; ++row) app.gfx.piece({order[row == 0 ? i : 7 - i], row == 0 ? Color::Black : Color::White}, {i * size, strip.y + row * size, size, size});
        }
        list_.view = {0, strip.y + strip.h + 8, ScreenWidth, bottom - strip.y - strip.h - 8};
        int y = list_.view.y - static_cast<int>(list_.offset) + 8;
        const int start = y;
        const Gfx::Clipped clipped(app.gfx, list_.view);
        const auto heading = [&](const char* name, const std::string& value) {
            app.gfx.middle(name, 16, y + 18, 34, t.onBack);
            app.gfx.middle(value, ScreenWidth - 16, y + 20, 19, t.onBack, Align::Right, Bold, 300);
            y += 46;
        };
        const auto place = [&](int id, const SDL_Rect& rect, bool on) {
            if (on) for (const auto& [inset, width, color] : {std::tuple{0, 6, t.deep}, {6, 4, t.accent}}) {
                const SDL_Rect r{rect.x + inset, rect.y + inset, rect.w - 2 * inset, rect.h - 2 * inset};
                app.gfx.fill({r.x, r.y, r.w, width}, color), app.gfx.fill({r.x, r.y + r.h - width, r.w, width}, color);
                app.gfx.fill({r.x, r.y, width, r.h}, color), app.gfx.fill({r.x + r.w - width, r.y, width, r.h}, color);
            }
            clippedZone(app, rect, list_.view, id);
        };
        std::string worn;
        for (const Theme& theme : themes()) if (app.settings.theme == theme.key) worn = tr(theme.name);
        heading("Robe du chat", worn);
        const Theme* current = &app.theme();
        for (int i = 0; i < static_cast<int>(themes().size()); ++i) {
            const Theme& coat = themes()[i];
            const SDL_Rect rect{16 + i % 5 * 106, y + i / 5 * 106, 100, 100};
            app.gfx.fill(rect, coat.back);
            {
                const Gfx::Clipped inside(app.gfx, rect);
                app.gfx.setCoat(coat);
                app.gfx.cat("chat/vus", rect.x + 8.0F, rect.y + 6.0F, 0.42F, coat.back);
                app.gfx.setCoat(*current);
            }
            place(i, rect, app.settings.theme == coat.key);
        }
        y += (static_cast<int>(themes().size()) + 4) / 5 * 106 + 14;
        std::string board;
        for (const BoardStyle& style : boardStyles()) if (app.settings.board == style.key) board = tr(style.name);
        heading("Plateau", board);
        for (int i = 0; i < static_cast<int>(boardStyles().size()); ++i) {
            const SDL_Rect rect{16 + i % 6 * 89, y + i / 6 * 89, 83, 83};
            {
                const Gfx::Clipped inside(app.gfx, rect);
                app.gfx.board({rect.x, rect.y, 168, 168}, boardStyles()[i]);
            }
            place(100 + i, rect, app.settings.board == boardStyles()[i].key);
        }
        y += (static_cast<int>(boardStyles().size()) + 5) / 6 * 89 + 14;
        std::string pieces;
        for (const PieceSet& set : pieceSets()) if (app.settings.pieces == set.key) pieces = tr(set.name);
        heading("Pièces", pieces);
        for (int i = 0; i < static_cast<int>(pieceSets().size()); ++i) {
            const SDL_Rect rect{16 + i % 3 * 178, y + i / 3 * 118, 172, 112};
            const SDL_Color ink = tile(app, rect, darkColor(t.card) ? t.dark : t.card);  // une pièce noire doit s'y voir
            samples(app, pieceSets()[i].key, {rect.x + 22, rect.y + 14, 128, 62});
            app.gfx.middle(pieceSets()[i].name, rect.x + 86, rect.y + 93, 18, ink, Align::Center, Bold, 150);
            place(200 + i, rect, app.settings.pieces == pieceSets()[i].key);
        }
        y += (static_cast<int>(pieceSets().size()) + 2) / 3 * 118 + 14 + SafeBottom;
        height_ = y - start + 8;
        list_.bar(app, height_);
    }

    void draw(App& app) override {
        if (tall()) return drawTall(app);
        const Theme& t = app.theme();
        title(app, "Réglages");
        drawTabs(app, 1);
        drawPreview(app);
        app.gfx.middle("Robe du chat", 456, 114, 34, t.onBack);
        for (int i = 0; i < static_cast<int>(themes().size()); ++i) {
            setting::coat(app, themes()[i], {456 + i * 89, 140, 85, 85}, i, focus_.id == i);
        }
        app.gfx.middle("Plateau", 456, 288, 34, t.onBack);
        for (int i = 0; i < static_cast<int>(boardStyles().size()); ++i) {
            const SDL_Rect rect{456 + i * 67, 314, 61, 61};
            app.gfx.clip(&rect);
            app.gfx.board({rect.x, rect.y, 122, 122}, boardStyles()[i]);
            app.gfx.clip(nullptr);
            setting::mark(app, rect, 100 + i, focus_.id == 100 + i, app.settings.board == boardStyles()[i].key);
        }
        const int shown = focus_.id >= 100 && focus_.id < 200 ? focus_.id - 100 : -1;
        std::string board;
        for (std::size_t i = 0; i < boardStyles().size(); ++i) {
            if (shown == static_cast<int>(i) || (shown < 0 && app.settings.board == boardStyles()[i].key)) board = tr(boardStyles()[i].name);
        }
        app.gfx.middle(board, 1254, 290, 18, t.onBack, Align::Right, Plain, 400);
        app.gfx.middle("Pièces", 456, 416, 34, t.onBack);
        const std::string active = app.skins->activePack();
        for (int i = 0; i <= static_cast<int>(pieceSets().size()) - (Web ? 1 : 0); ++i) {  // pas de carte SD dans une page
            const SDL_Rect rect{456 + i % 7 * 115, 442 + i / 7 * 109, 108, 104};
            const bool card = i == static_cast<int>(pieceSets().size());
            const bool on = card ? !active.empty() : active.empty() && app.settings.pieces == pieceSets()[i].key;
            const int id = card ? SdCard : 200 + i;
            const SDL_Color ink = choice(app, rect, on);
            if (card) {
                app.gfx.glyph("+", rect.x + 54.0F, rect.y + 38.0F, 54, on ? ink : t.action, Title);
            } else {
                if (darkColor(t.card) && !on) app.gfx.fill({rect.x + 3, rect.y + 6, 102, 62}, t.dark);  // une pièce noire doit s'y voir
                samples(app, pieceSets()[i].key, {rect.x + 3, rect.y + 12, 102, 50});
            }
            app.gfx.middle(!card ? pieceSets()[i].name : on ? active : "Carte SD", rect.x + 54, rect.y + 84, 15, ink, Align::Center, Bold, 104);
            if (focus_.id == id) frame(app, rect);
            app.zone(rect, id);
        }
        footer(app, {{Action::Confirm, "Appliquer"}, {Action::L, "Onglet"}, {Action::Back, "Retour"}});
    }

private:
    static constexpr int SdCard = 300;

    static void samples(App& app, const std::string& set, const SDL_Rect& rect) {
        const int size = rect.h, gap = rect.w - 2 * size;
        const SDL_Rect left{rect.x, rect.y, size, size}, right{rect.x + size + gap, rect.y, size, size};
        if (!drawnPieces(set, true).empty()) {
            app.gfx.sign(drawnPieces(set, true) + "wn", left);
            app.gfx.sign(drawnPieces(set, false) + "bq", right);
        } else {
            app.gfx.image("pieces/" + set + "/wn", left);
            app.gfx.image("pieces/" + set + "/bq", right);
        }
    }

    // Le chat regarde le plateau qu'il porte.
    static void drawPreview(App& app) {
        static const chess::Position position = chess::positionFromFen("r2q1rk1/ppp2ppp/2npbn2/2b1p3/2B1P3/2NPBN2/PPP2PPP/R2Q1RK1 w - - 0 8");
        const SDL_Rect rect{56, 314, 344, 344}, head{0, 92, 424, 222};
        app.gfx.clip(&head);
        app.gfx.cat("court/bas", 37, -53, 1.91F, app.theme().back);
        app.gfx.clip(nullptr);
        app.gfx.board(rect);
        const int size = rect.w / 8;
        for (int square = 0; square < 64; ++square) {
            app.gfx.piece(position.squares[square], {rect.x + square % 8 * size, rect.y + (7 - square / 8) * size, size, size});
        }
    }

    void cycleSkin(App& app) {
        std::string error;
        if (!app.skins->refresh(error)) return app.toast(error);
        std::vector<std::string> names{""};
        for (const TexturePack& pack : app.skins->packs()) {
            if (pack.usable()) names.push_back(pack.name);
        }
        if (names.size() == 1) return app.toast("Ajoutez un skin dans switch/PawsAndPawns/skins sur la carte SD");
        const auto current = std::find(names.begin(), names.end(), app.skins->activePack());
        const std::size_t next = current == names.end() ? 0 : (current - names.begin() + 1) % names.size();
        if (!app.skins->setActivePack(names[next], error)) return app.toast(error);
        app.applySkin();
        const TexturePack* pack = app.skins->findPack(names[next]);
        if (pack != nullptr && pack->validAssetCount < static_cast<int>(pack->assets.size())) {
            app.toast(say("Skin incomplet : {0}, {1}", {plural(pack->missingCount(), "fichier absent", "fichiers absents"),
                                                    plural(pack->invalidCount(), "invalide", "invalides")}));
        }
    }

    Focus focus_;
    bool first_ = true;
    Flick list_;
    int height_ = 0;
};

class LanguageScreen : public Screen {
public:
    explicit LanguageScreen(const App& app) {
        for (int i = 0; i < static_cast<int>(languages().size()); ++i) if (app.settings.language == languages()[i].code) focus_.id = i + 1;
    }

    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        const int chosen = focus_.update(app, input);
        if (chosen < 0) return;
        app.settings.language = chosen == 0 ? "" : languages()[chosen - 1].code;
        app.applyLanguage();
        if (!app.settings.save()) app.toast("Enregistrement des réglages impossible");
    }

    void draw(App& app) override {
        column(app, "chat/calme", {upper(tr("Bonjour"))}, plural(languages().size(), "langue", "langues"), "Par défaut, celle de la console");
        title(app, "Langue", Content.x);
        for (int i = 0; i <= static_cast<int>(languages().size()); ++i) {
            // La première tuile, double, suit la console.
            const int place = i == 0 ? 0 : i + 1;
            const int row = std::min(104, Content.h / 8);
            const SDL_Rect rect = tall() ? SDL_Rect{Content.x + (i == 0 ? 0 : (i - 1) % 2 * 267), Content.y + (i + 1) / 2 * row, i == 0 || (i % 2 == 1 && i == static_cast<int>(languages().size())) ? Content.w : 261, row - 6}
                                         : SDL_Rect{Content.x + place % 3 * 280, Content.y + place / 3 * 113, i == 0 ? 550 : 270, 105};
            const bool on = i == 0 ? app.settings.language.empty() : app.settings.language == languages()[i - 1].code;
            const SDL_Color ink = tall() ? tile(app, rect, on ? app.theme().accent : app.theme().card) : choice(app, rect, on);
            app.gfx.middle(i == 0 ? "Langue de la console" : languages()[i - 1].name, rect.x + 22, rect.y + (i == 0 ? rect.h * 2 / 5 : rect.h / 2), 36, ink, Align::Left, Title, rect.w - 44);
            if (i == 0) app.gfx.middle(on ? language().name : "Automatique", rect.x + 22, rect.y + rect.h * 3 / 4, 18, ink, Align::Left, Plain, rect.w - 44);
            if (focus_.id == i && !tall()) frame(app, rect);
            app.zone(rect, i);
        }
        footer(app, {{Action::Confirm, "Choisir"}, {Action::Back, "Retour"}}, Content.x);
    }

private:
    Focus focus_;
};

constexpr int RowStep = 70, RowHeight = 64;  // lignes des crédits

// Les auteurs et les licences ; les liens et les textes complets sont dans THIRD_PARTY_NOTICES.
class CreditsScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (tall()) list_.update(input, height_);
        if (input.action == Action::Back) app.pop();
    }

    Flick list_;
    int height_ = 0;

    void draw(App& app) override {
        struct Entry { const char *name, *role, *licence; };
        static constexpr Entry Entries[] = {
            {"Stockfish 11", "Par les auteurs de Stockfish : le moteur des bots, modifié", "GPLv3"},
            {"Green Chess", "Les pièces, sauf les chats, d'après des images de Wikipédia", "CC BY-SA 3.0"},
            {"Lichess", "Les problèmes et les noms des ouvertures", "CC0"},
            {"Voix des chats", "Tobias Puderer, PantheraLeo1359531, Dan Crosby, Luisalvaz et d'autres", "CC BY-SA, BY"},
            {"Alumni Sans, Onest", "Les polices de caractères", "OFL 1.1"},
            {"Chess.com", "Le pion est une marque de Chess.com, LLC", ""},
        };
        column(app, "chat/calme", {upper(tr("Merci"))}, "Par lucarchives",
               "Liens et licences complètes : fichier THIRD_PARTY_NOTICES, dans le paquet et sur GitHub.");
        title(app, "Crédits", Content.x);
        int y = Content.y;
        if (tall()) {
            list_.view = {0, Content.y, ScreenWidth, ScreenHeight - Content.y};
            backButton(app);
            const Gfx::Clipped clipped(app.gfx, list_.view);
            y -= static_cast<int>(list_.offset);
            const int start = y;
            for (const Entry& entry : Entries) {
                const int text = app.gfx.paragraphHeight(entry.role, Content.w - 36, 19);
                const SDL_Rect rect{Content.x, y, Content.w, text + 66};
                const SDL_Color ink = tile(app, rect, app.theme().card);
                app.gfx.middle(entry.name, rect.x + 18, y + 28, 35, ink, Align::Left, Title, 330);
                app.gfx.middle(entry.licence, rect.x + rect.w - 18, y + 29, 24, app.theme().action, Align::Right, Title, 170);
                app.gfx.paragraph(entry.role, rect.x + 18, y + 50, Content.w - 36, 19, ink);
                y += rect.h + 6;
            }
            y += 10 + app.gfx.paragraph("Projet non officiel, sans lien avec Nintendo, Chess.com ou Lichess.", Content.x, y + 10, Content.w, 19, app.theme().onBack);
            height_ = y - start + 30 + SafeBottom;
            return;
        }
        for (const Entry& entry : Entries) {
            const SDL_Rect rect{Content.x, y, Content.w, RowHeight};
            const SDL_Color ink = choice(app, rect, false);
            const int used = *entry.licence == 0 ? 0 : 24 + app.gfx.middle(entry.licence, rect.x + rect.w - 26, y + RowHeight / 2, 34, app.theme().action, Align::Right, Title, 260);
            app.gfx.middle(entry.name, rect.x + 26, y + 22, 34, ink, Align::Left, Title, rect.w - 52 - used);
            app.gfx.middle(entry.role, rect.x + 26, y + 49, 18, ink, Align::Left, Plain, rect.w - 52 - used);
            y += RowStep;
        }
        note(app, "Projet non officiel, sans lien avec Nintendo, Chess.com ou Lichess.", Content.x, y + 22, Content.w);
        footer(app, {{Action::Back, "Retour"}}, Content.x);
    }
};

#ifdef PAWS_WEB
// Dans un navigateur, la progression part avec l'icône de l'app : une copie la garde, ou la passe à un autre appareil.
class ProgressScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) app.pop();
    }

    void draw(App& app) override {
        webWords(tr("Remplacer la progression de cet appareil par cette copie ?").c_str(), tr("Ce fichier n'est pas une copie de Paws and Pawns.").c_str());
        column(app, "chat/calme", {upper(tr("Profil"))}, "Sur cet appareil", "Vos parties, succès et réglages partent avec l'icône de l'app si vous la retirez. Gardez-en une copie.");
        title(app, "Ma progression", Content.x);
        if (tall()) backButton(app);
        struct Offer { const char *name, *label, *detail; };
        static constexpr Offer offers[] = {{"copie", "Enregistrer une copie", "Un fichier à ranger où vous voulez"},
                                           {"reprise", "Reprendre une copie", "Elle remplace la progression de cet appareil"}};
        SDL_Rect rect{Content.x, Content.y, Content.w, 104};
        for (const Offer& offer : offers) {
            const SDL_Color ink = tile(app, rect, &offer == offers ? app.theme().accent : app.theme().card);
            app.gfx.middle(offer.label, rect.x + 22, rect.y + 39, 42, ink, Align::Left, Title, rect.w - 80);
            app.gfx.middle(offer.detail, rect.x + 22, rect.y + 75, 19, ink, Align::Left, Plain, rect.w - 80);
            chevron(app, rect.x + rect.w - 28, rect.y + rect.h / 2, 11, ink);
            webButton(offer.name, tr(offer.label).c_str(), rect.x, rect.y, rect.w, rect.h, ScreenWidth, ScreenHeight);
            rect.y += rect.h + 8;
        }
        app.gfx.paragraph("Les mises à jour se font seules et gardent votre progression : inutile de remettre l'icône.", Content.x, rect.y + 12, Content.w, 19, app.theme().onBack);
        if (!tall()) footer(app, {{Action::Back, "Retour"}}, Content.x);
    }
};
#endif

class SettingsScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        const int chosen = setting::update(app, focus_, input);
        if (changeTab(app, input, chosen, 0)) return;
        if (chosen == UpdateId) app.push(makeUpdateScreen());
        else if (chosen == TutorialId) app.push(makeTutorialScreen(true));
        else if (chosen == CreditsId) app.push(makeCreditsScreen());
#ifdef PAWS_WEB
        else if (chosen == ProgressId) app.push(std::make_unique<ProgressScreen>());
#endif
    }

    void drawTall(App& app) {
        title(app, "Réglages");
        backButton(app);
        drawTabs(app, 0);
        static constexpr setting::Row rows[] = {setting::Effects, setting::Music, setting::Animations, setting::LegalMoves, setting::Coordinates, setting::Letters, setting::Tongue};
        int need = 74;
        for (const setting::Row row : rows) need += setting::heightOf(row) + 6;
        const bool apart = Content.h >= need + 74;  // sinon, trois boutons sur la même ligne
        if (apart) need += 74;
        if (Content.h >= need + 152) column(app, "chat/calme", {upper(language().name), Jaw::Flat, 202, 82}, "Paws and Pawns",
                                            say("Version {0}, par lucarchives. Logiciel libre, GPLv3.", {update::currentVersion()}));
        // Ce qui reste de place écarte un peu les lignes.
        const int gap = 6 + std::clamp((Content.h - need) / 8, 0, 8);
        SDL_Rect rect = Content;
        for (const setting::Row row : rows) {
            rect.h = setting::heightOf(row);
            setting::draw(app, row, rect, focus_);
            rect.y += rect.h + gap;
        }
        if (apart) {
            rect.h = 68;
            setting::line(app, rect, ProgressId, false, "Ma progression", "La garder ou la reprendre", tr("Copie"));
            rect.y += rect.h + gap;
        }
        static const char* last[3] = {"Par où commencer", "Crédits", "Ma progression"};
        const int count = apart ? 2 : 3, step = (Content.w + 6) / count;
        for (int i = 0; i < count; ++i) {
            const SDL_Rect button{Content.x + i * step, rect.y, step - 6, 68};
            const SDL_Color ink = tile(app, button, app.theme().card);
            app.gfx.middle(last[i], button.x + button.w / 2, button.y + 34, 33, ink, Align::Center, Title, button.w - 20);
            app.zone(button, i == 0 ? TutorialId : i == 1 ? CreditsId : ProgressId);
        }
    }

    void draw(App& app) override {
        if (tall()) return drawTall(app);
        column(app, "chat/calme", {upper(language().name), Jaw::Flat, 202, 82}, "Paws and Pawns",
               say("Version {0}, par lucarchives. Avec Stockfish 11. Logiciel libre, GPLv3.", {update::currentVersion()}));
        title(app, "Réglages", Content.x, 380);
        drawTabs(app, 0);
        SDL_Rect rect{Content.x, Content.y, Content.w, setting::Height};
        for (const setting::Row row : {setting::Tongue, setting::Effects, setting::Music, setting::Animations, setting::Letters, setting::Coordinates, setting::LegalMoves}) {
            setting::draw(app, row, rect, focus_);
            rect.y += setting::Step;
        }
        // Une page web se met à jour seule, mais sa progression tient à son icône.
        if (Web) setting::line(app, rect, ProgressId, focus_.id == ProgressId, "Ma progression", "La garder ou la reprendre", tr("Copie"));
        else setting::line(app, rect, UpdateId, focus_.id == UpdateId, "Mise à jour", "Cherche une nouvelle version sur GitHub", update::currentVersion());
        rect.y += setting::Step;
        rect.w = (Content.w - 6) / 2;
        setting::line(app, rect, TutorialId, focus_.id == TutorialId, "Par où commencer", "La page de bienvenue", "Voir");
        rect.x += rect.w + 6;
        setting::line(app, rect, CreditsId, focus_.id == CreditsId, "Crédits", "Les auteurs et les licences", "Voir");
        footer(app, {{Action::Confirm, "Modifier"}, {Action::L, "Onglet"}, {Action::Back, "Retour"}}, Content.x);
    }

private:
    enum { UpdateId = 20, TutorialId, CreditsId, ProgressId };
    Focus focus_{setting::Tongue};
};

}  // namespace

std::unique_ptr<Screen> makeHomeScreen() { return std::make_unique<HomeScreen>(); }
std::unique_ptr<Screen> makeBotsScreen() { return std::make_unique<BotsScreen>(); }
std::unique_ptr<Screen> makeHotseatScreen() { return std::make_unique<HotseatScreen>(); }
std::unique_ptr<Screen> makeAppearanceScreen() { return std::make_unique<AppearanceScreen>(); }
std::unique_ptr<Screen> makeLanguageScreen(const App& app) { return std::make_unique<LanguageScreen>(app); }
std::unique_ptr<Screen> makeSettingsScreen() { return std::make_unique<SettingsScreen>(); }
std::unique_ptr<Screen> makeCreditsScreen() { return std::make_unique<CreditsScreen>(); }
