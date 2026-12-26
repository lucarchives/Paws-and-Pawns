// Accueil, choix du bot, partie à deux, réglages et apparence.
#include "bots.hpp"
#include "openings.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <tuple>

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

void greet(App& app, const std::string& bot, int delay) {
    app.audio.stop("v-");
    app.audio.play(voiceOf(bot), 1, 1, delay);
}

namespace {

// Accueil : cinq familles, seule celle du curseur est dépliée ; le chat dit le choix.
class HomeScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Plus || input.action == Action::Back) {
            app.ask("Quitter Paws and Pawns ?", "Vos réglages et votre progression sont enregistrés.",
                    {"Rester", "Quitter"}, [&app](int choice) { if (choice == 1) app.quit(); });
            return;
        }
        if (input.action == Action::Y) return app.push(makeProfileScreen());
        if (first_ || (focus_ == Resume && app.saved.latest() == nullptr)) focus_ = app.saved.latest() != nullptr ? Resume : BotGame;
        first_ = false;
        const int least = app.saved.latest() != nullptr ? Resume : BotGame, before = focus_;
        if (input.action == Action::Up) focus_ = focus_ > least ? focus_ - 1 : Settings;
        if (input.action == Action::Down) focus_ = focus_ < Settings ? focus_ + 1 : least;
        if (focus_ != before) moved(app);
        if (input.tapped) {
            const int id = app.hit(input.x, input.y);
            if (id >= FamilyId) {
                // Une famille fermée se déplie ; celles d'une seule entrée s'ouvrent.
                const Family& family = families()[id - FamilyId];
                focus_ = family.first;
                if (family.count == 1) open(app, focus_);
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
        const Theme& t = app.theme();
        const SavedGame* waiting = app.saved.latest();
        const int focus = first_ ? (waiting != nullptr ? Resume : BotGame) : focus_ == Resume && waiting == nullptr ? BotGame : focus_;
        drawCat(app, focus);
        const SDL_Rect cat{0, 0, Side, ScreenHeight};
        app.zone(cat, focus);

        const SDL_Color ink = tile(app, {Side, 0, ScreenWidth - Side, ScreenHeight}, t.card);
        app.gfx.image("logo", {892, 18, 54, 54});
        app.gfx.middle("Paws and Pawns", 960, 45, 38, ink, Align::Left, Title, 300);
        int y = 92;
        if (waiting != nullptr) y = drawWaiting(app, *waiting, y, focus == Resume);
        const bool tight = waiting != nullptr && focus != Resume;
        const int closed = waiting == nullptr ? 76 : tight ? 62 : 80, size = tight ? 46 : 56;
        for (int f = 0; f < 5; ++f) {
            const Family& family = families()[f];
            const bool on = focus >= family.first && focus < family.first + family.count;
            if (!on) {
                const SDL_Rect row{Side, y, ScreenWidth - Side, closed};
                app.gfx.middle(family.name, 892, y + closed / 2, size, ink, Align::Left, Title, 360);
                app.zone(row, FamilyId + f);
                y += closed;
                continue;
            }
            const int step = tight ? 41 : 45, head = tight ? 66 : 84;
            const SDL_Rect panel{Side, y, ScreenWidth - Side, head + (family.count > 1 ? family.count * step + 14 : 0)};
            const SDL_Color light = tile(app, panel, t.deep);
            app.gfx.middle(family.name, 892, y + head / 2, tight ? 54 : 66, light, Align::Left, Title, 360);
            if (family.count == 1) app.zone(panel, family.first);
            for (int i = 0; i < family.count && family.count > 1; ++i) {
                const int id = family.first + i;
                const SDL_Rect row{Side, y + head + i * step, ScreenWidth - Side, step};
                const SDL_Color word = id == focus ? tile(app, row, t.accent) : light;
                const std::string due = waitingFor(app, id);
                const int room = due.empty() ? 360 : 360 - app.gfx.textWidth(due, 17) - 16;
                app.gfx.middle(entries()[id], 892, row.y + step / 2, 25, word, Align::Left, Bold, room);
                if (!due.empty()) app.gfx.middle(due, 1252, row.y + step / 2, 17, id == focus ? word : t.soft, Align::Right, Plain);
                app.zone(row, id);
            }
            y += panel.h + 8;
        }
        hints(app, {892, 672, 372, 28}, {{Action::Confirm, "Choisir"}, {Action::Y, "Profil"}, {Action::Plus, "Quitter"}}, ink);
    }

private:
    enum Entry { Resume, BotGame, TwoPlayers, OnlineGame, Practise, Puzzles, Courses, Openings, ChessCom, Settings };
    struct Family { const char* name; int first, count; };
    static constexpr int Side = 864, FamilyId = 100;

    static const std::vector<Family>& families() {
        static const std::vector<Family> list = {{"Jouer", BotGame, 3}, {"Progresser", Practise, 2}, {"Apprendre", Courses, 2}, {"Chess.com", ChessCom, 1}, {"Réglages", Settings, 1}};
        return list;
    }
    static const std::vector<const char*>& entries() {
        static const std::vector<const char*> list = {"Reprendre", "Contre un bot", "À deux", "En ligne", "Entraînement", "Problèmes", "Leçons", "Ouvertures", "Chess.com", "Réglages"};
        return list;
    }

    // Chaque entrée a son bruit, une fois que le curseur s'y repose.
    void moved(App& app) const {
        app.audio.play("cran");
        app.audio.stop("entree-");
        if (focus_ != Resume) app.audio.play("entree-" + std::to_string(focus_), 1, 1, 200);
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
            default: break;
        }
    }

    // Ce qui attend aujourd'hui, à droite de l'entrée.
    static std::string waitingFor(App& app, int id) {
        if ((id == BotGame && app.saved.at(SavedGames::Bot)) || (id == TwoPlayers && app.saved.at(SavedGames::Hotseat)) || (id == Practise && app.saved.at(SavedGames::Training))) return tr("à reprendre");
        const std::size_t due = id == Openings ? app.revisions.dueOpenings(today()).size() : id == Puzzles ? app.revisions.dueMistakes(today()).size() : 0;
        return due == 0 ? std::string{} : say("{0} à revoir", {std::to_string(due)});
    }

    static void drawCat(App& app, int focus) {
        const Theme& t = app.theme();
        const Jaw jaw = focus == Courses ? Jaw::Flat : focus == Puzzles ? Jaw::Pout : Jaw::Grin;
        app.gfx.cat(focus == Courses ? "accueil/lunettes" : "accueil/normal", 0, 0, 1, t.back);
        const bool grin = jaw == Jaw::Grin;
        const SDL_FRect mouth{82, grin ? 414.0F : jaw == Jaw::Pout ? 436.0F : 446.0F, 700, grin ? 278.0F : 226.0F};
        const float bend = grin ? 0.2F : 0.12F;
        app.gfx.mouth(mouth, jaw, t.jaw, bend);
        const std::string word = upper(tr(entries()[focus]));
        app.gfx.teeth(word, mouth, jaw, t.teeth, bend, grin ? 0.05F : 0.075F, letters(word) < 7 ? 0.15F : grin ? 0.075F : 0.06F);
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

    int focus_ = BotGame;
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
        if (input.action == Action::X) return app.push(makePaceScreen(app.settings.botPace));
        if (input.action == Action::Minus) {
            app.settings.botColor = (app.settings.botColor + 1) % 3;
            app.settings.save();
            return;
        }
        const int chosen = focus_.update(app, input);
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
    static constexpr int TabId = 400, LevelId = 300, Play = 100;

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
        constexpr int X = 866, W = ScreenWidth - X;
        namedCat(app, key, bot.name, {X, 0, W, 474}, groundOf(app, key), -5);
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
        const SDL_Color word = tile(app, go, focus_.id == Play ? t.accent : t.action);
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
            setup.twoPads = app.settings.twoPads;
            if (setup.twoPads && !app.pairPads()) return app.toast("Il faut deux Joy-Con ou deux manettes. Sinon, choisissez Tactile");
            return app.replace(makeGameScreen(setup));
        }
        if (chosen < 0) return;
        if (chosen >= 300) app.settings.twoPads = chosen == 301;
        else if (chosen >= 200) app.settings.hotseatSide = chosen - 200;
        else app.settings.autoRotate = chosen == 1;
        app.settings.save();
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        // Les deux joueurs face à face.
        const bool black = app.settings.hotseatSide == 1;
        app.gfx.fill({0, 0, 400, 360}, rgb(0x8f7cc4));
        app.gfx.fill({0, 360, 400, 360}, t.accent);
        const SDL_Rect low{0, 360, 400, 360}, high{0, 0, 400, 360};
        constexpr float Scale = 1.66F, X = 200 - 100 * Scale, Y = 44 - 77 * Scale;
        app.gfx.clip(&high);
        app.gfx.upsideDown(200, 180);
        talkingCat(app, black ? "court/blanc-vus" : "court/vus", X, Y, Scale, rgb(0x8f7cc4), {tr("J2"), Jaw::Grin, 196, 66, 0.34F});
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
            const SDL_Rect rect{424 + k * 138, 344, 134, 92};
            sideButton(app, rect, k, app.settings.hotseatSide == k, focus_.id == 200 + k);
            app.zone(rect, 200 + k);
        }
        note(app, "Commandes", 844, 326, 400);
        static const char* controls[2] = {"Tactile", "2 Joy-Con"};
        for (int k = 0; k < 2; ++k) {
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
        app.gfx.middle(app.settings.twoPads ? "Un Joy-Con chacun, tenu de côté : le stick vise, le bouton de droite valide" : "Touchez une pièce puis sa case, ou faites-la glisser",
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
        const int chosen = focus_.update(app, input);
        if (changeTab(app, input, chosen, 1) || chosen < 0) return;
        Settings& s = app.settings;
        if (chosen < 100) {
            s.theme = themes()[chosen].key;
            app.applyTheme();
            app.audio.stop("valide");
            app.audio.play("robe");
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

    void draw(App& app) override {
        const Theme& t = app.theme();
        title(app, "Réglages");
        drawTabs(app, 1);
        drawPreview(app);
        app.gfx.middle("Robe du chat", 456, 114, 34, t.onBack);
        for (int i = 0; i < static_cast<int>(themes().size()); ++i) {
            const Theme& coat = themes()[i];
            const SDL_Rect rect{456 + i * 89, 140, 85, 85};
            app.gfx.fill(rect, coat.back);
            app.gfx.clip(&rect);
            coatCat(app, coat, rect);
            app.gfx.clip(nullptr);
            app.gfx.middle(coat.name, rect.x + 42, rect.y + 103, 15, t.onBack, Align::Center, Plain, 87);
            mark(app, rect, i, app.settings.theme == coat.key);
        }
        app.gfx.middle("Plateau", 456, 288, 34, t.onBack);
        for (int i = 0; i < static_cast<int>(boardStyles().size()); ++i) {
            const SDL_Rect rect{456 + i * 67, 314, 61, 61};
            app.gfx.clip(&rect);
            app.gfx.board({rect.x, rect.y, 122, 122}, boardStyles()[i]);
            app.gfx.clip(nullptr);
            mark(app, rect, 100 + i, app.settings.board == boardStyles()[i].key);
        }
        const int shown = focus_.id >= 100 && focus_.id < 200 ? focus_.id - 100 : -1;
        std::string board;
        for (std::size_t i = 0; i < boardStyles().size(); ++i) {
            if (shown == static_cast<int>(i) || (shown < 0 && app.settings.board == boardStyles()[i].key)) board = tr(boardStyles()[i].name);
        }
        app.gfx.middle(board, 1254, 290, 18, t.onBack, Align::Right, Plain, 400);
        app.gfx.middle("Pièces", 456, 416, 34, t.onBack);
        const std::string active = app.skins->activePack();
        for (int i = 0; i <= static_cast<int>(pieceSets().size()); ++i) {
            const SDL_Rect rect{456 + i % 6 * 134, 442 + i / 6 * 109, 128, 104};
            const bool card = i == static_cast<int>(pieceSets().size());
            const bool on = card ? !active.empty() : active.empty() && app.settings.pieces == pieceSets()[i].key;
            const int id = card ? SdCard : 200 + i;
            const SDL_Color ink = choice(app, rect, on);
            if (card) {
                app.gfx.glyph("+", rect.x + 64.0F, rect.y + 38.0F, 54, on ? ink : t.action, Title);
            } else {
                samples(app, pieceSets()[i].key, {rect.x + 12, rect.y + 10, 104, 58});
            }
            app.gfx.middle(!card ? pieceSets()[i].name : on ? active : "Carte SD", rect.x + 64, rect.y + 84, 17, ink, Align::Center, Bold, 118);
            if (focus_.id == id) frame(app, rect);
            app.zone(rect, id);
        }
        footer(app, {{Action::Confirm, "Appliquer"}, {Action::L, "Onglet"}, {Action::Back, "Retour"}});
    }

private:
    static constexpr int SdCard = 300;

    // Le choix actif est entouré d'ambre ; le curseur, d'un cadre double.
    void mark(App& app, const SDL_Rect& rect, int id, bool active) {
        const Theme& t = app.theme();
        if (focus_.id == id) {
            frame(app, {rect.x - 4, rect.y - 4, rect.w + 8, rect.h + 8});
        } else if (active) {
            for (const SDL_Rect& side : {SDL_Rect{rect.x - 4, rect.y - 4, rect.w + 8, 6}, {rect.x - 4, rect.y + rect.h - 2, rect.w + 8, 6},
                                         {rect.x - 4, rect.y - 4, 6, rect.h + 8}, {rect.x + rect.w - 2, rect.y - 4, 6, rect.h + 8}}) app.gfx.fill(side, t.accent);
        }
        if (active) medal(app, "bon", {rect.x + rect.w - 18, rect.y - 8, 26, 26});
        app.zone(rect, id);
    }

    // Le chat du Chesshire dans une autre robe que celle de l'application.
    static void coatCat(App& app, const Theme& coat, const SDL_Rect& rect) {
        const Theme* current = &app.theme();
        app.gfx.setCoat(coat);
        app.gfx.cat("chat/vus", rect.x + 7.0F, rect.y + 3.0F, 71 / 200.0F, coat.back);
        app.gfx.setCoat(*current);
    }

    static void samples(App& app, const std::string& set, const SDL_Rect& rect) {
        const int size = rect.h, gap = rect.w - 2 * size;
        const SDL_Rect left{rect.x, rect.y, size, size}, right{rect.x + size + gap, rect.y, size, size};
        if (set == "chats") {
            app.gfx.sign("piece/wn", left);
            app.gfx.sign("piece/bq", right);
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
            const SDL_Rect rect{Content.x + place % 3 * 280, Content.y + place / 3 * 113, i == 0 ? 550 : 270, 105};
            const bool on = i == 0 ? app.settings.language.empty() : app.settings.language == languages()[i - 1].code;
            const SDL_Color ink = choice(app, rect, on);
            app.gfx.middle(i == 0 ? "Langue de la console" : languages()[i - 1].name, rect.x + 22, rect.y + (i == 0 ? 42 : 52), 36, ink, Align::Left, Title, rect.w - 44);
            if (i == 0) app.gfx.middle(on ? language().name : "Automatique", rect.x + 22, rect.y + 78, 18, ink, Align::Left, Plain, rect.w - 44);
            if (focus_.id == i) frame(app, rect);
            app.zone(rect, i);
        }
        footer(app, {{Action::Confirm, "Choisir"}, {Action::Back, "Retour"}}, Content.x);
    }

private:
    Focus focus_;
};

constexpr int RowStep = 70, RowHeight = 64;  // lignes des réglages et des crédits

// Les auteurs et les licences ; les liens et les textes complets sont dans THIRD_PARTY_NOTICES.
class CreditsScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) app.pop();
    }

    void draw(App& app) override {
        struct Entry { const char *name, *role, *licence; };
        static constexpr Entry Entries[] = {
            {"Chess NX v2", "Par DanyBOMB : règles, Lichess, skins et audio", "MIT"},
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

class SettingsScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        Settings& s = app.settings;
        // Gauche et droite règlent le volume de la ligne ; A passe au suivant, puis revient à zéro.
        if (int* volume = volumeOf(s, focus_.id); volume != nullptr && (input.action == Action::Left || input.action == Action::Right)) {
            return setVolume(app, *volume, *volume + (input.action == Action::Left ? -1 : 1));
        }
        const int chosen = focus_.update(app, input);
        if (focus_.id >= BarId) focus_.id = focus_.id / BarId == 1 ? EffectsRow : MusicRow;  // un doigt sur une barre
        if (changeTab(app, input, chosen, 0) || chosen < 0) return;
        if (chosen >= BarId) {
            int& volume = *volumeOf(s, focus_.id);
            // Toucher la seule barre allumée coupe le son.
            const int wanted = chosen % BarId;
            return setVolume(app, volume, wanted == 1 && volume == 1 ? 0 : wanted);
        }
        const auto toggle = [&](bool& value) {
            value = !value;
            app.toggled(value);
        };
        switch (chosen) {
            case EffectsRow:
            case MusicRow: {
                int& volume = *volumeOf(s, chosen);
                return setVolume(app, volume, (volume + 1) % (VolumeSteps + 1));
            }
            case 2: toggle(s.localNotation); break;
            case 3: toggle(s.coordinates); break;
            case 4: toggle(s.legalMoves); break;
            case 5: return app.push(std::make_unique<LanguageScreen>(app));
            case 6: return app.push(makeUpdateScreen());
            case 7: return app.push(makeCreditsScreen());
            default: break;
        }
        if (!s.save()) app.toast("Enregistrement des réglages impossible");
    }

    void draw(App& app) override {
        const Settings& s = app.settings;
        column(app, "chat/calme", {upper(language().name), Jaw::Flat, 202, 82}, "Paws and Pawns",
               say("Version {0}, par lucarchives. D'après Chess NX de DanyBOMB (MIT) et Stockfish 11. Logiciel libre, GPLv3.", {update::currentVersion()}));
        title(app, "Réglages", Content.x, 380);
        drawTabs(app, 0);
        // Toujours lisible sans connaître la langue affichée.
        const std::string code = language().code;
        row(app, 0, 5, code == "en" ? "Language" : tr("Langue") + " / Language", s.language.empty() ? "Suit la langue de la console" : "Choisie dans l'application", language().name);
        volumeRow(app, 1, EffectsRow, "Effets sonores", "Les pièces, les menus et la voix des chats", s.effects);
        volumeRow(app, 2, MusicRow, "Musique", "La valse des menus", s.music);
        // Certaines langues n'ont pas d'initiales à elles : la notation internationale y est la seule.
        const bool local = s.localNotation && language().pieces[0] != 0;
        std::string letters;
        for (const char* piece : {"K", "Q", "R", "B", "N"}) letters += (letters.empty() ? "" : ", ") + (local ? localSan(piece) : piece);
        row(app, 3, 2, "Notation des coups", say("Exemple : {0}", {local ? localSan("Nf3") + ", " + localSan("Qxd5+") : "Nf3, Qxd5+"}), letters);
        row(app, 4, 3, "Coordonnées", "Lettres et chiffres dans les cases", {}, s.coordinates);
        row(app, 5, 4, "Coups possibles", "Une patte sur les cases où la pièce peut aller", {}, s.legalMoves);
        row(app, 6, 6, "Mise à jour", "Cherche une nouvelle version sur GitHub", update::currentVersion());
        row(app, 7, 7, "Crédits", "Les auteurs et les licences", "Voir");
        footer(app, {{Action::Confirm, "Modifier"}, {Action::L, "Onglet"}, {Action::Back, "Retour"}}, Content.x);
    }

private:
    static constexpr int EffectsRow = 1, MusicRow = 8, BarId = 100;  // barres : 101 à 105, puis 201 à 205

    static int* volumeOf(Settings& settings, int id) { return id == EffectsRow ? &settings.effects : id == MusicRow ? &settings.music : nullptr; }

    // On entend tout de suite le résultat : un coup joué, ou la valse elle-même.
    static void setVolume(App& app, int& volume, int wanted) {
        Settings& s = app.settings;
        volume = std::clamp(wanted, 0, VolumeSteps);
        app.audio.setVolumes(s.effects, s.music);
        app.audio.stop("valide");
        if (&volume == &s.effects) app.audio.play("pose");
        if (!s.save()) app.toast("Enregistrement des réglages impossible");
    }

    // Cinq barres qui montent ; aucune quand le son est coupé.
    void volumeRow(App& app, int line, int id, const char* label, const char* detail, int volume) {
        const Theme& t = app.theme();
        const bool on = focus_.id == id;
        const SDL_Rect rect{Content.x, Content.y + line * RowStep, Content.w, RowHeight};
        const SDL_Color ink = choice(app, rect, on);
        constexpr int Width = 24, Step = 32;
        const int left = rect.x + rect.w - 26 - VolumeSteps * Step + Step - Width, base = rect.y + rect.h - 12;
        app.zone(rect, id);
        for (int i = 0; i < VolumeSteps; ++i) {
            const int height = 8 + i * 8, x = left + i * Step;
            app.gfx.fill({x, base - height, Width, height}, i < volume ? (on ? ink : t.action) : mix(ink, on ? t.accent : t.card, 0.75F));
            app.zone({x - (Step - Width) / 2, rect.y, Step, rect.h}, (id == EffectsRow ? BarId : 2 * BarId) + i + 1);
        }
        int room = left - 20 - rect.x - 26;
        if (volume == 0) room -= 20 + app.gfx.middle("Coupé", left - 18, rect.y + rect.h / 2, 18, ink, Align::Right, Plain);
        app.gfx.middle(label, rect.x + 26, rect.y + 22, 34, ink, Align::Left, Title, room);
        app.gfx.middle(detail, rect.x + 26, rect.y + 49, 18, ink, Align::Left, Plain, room);
    }

    // Une valeur écrite, ou l'œil ouvert ou fermé.
    void row(App& app, int line, int id, const std::string& label, const std::string& detail, const std::string& value, bool on = false) {
        const Theme& t = app.theme();
        const SDL_Rect rect{Content.x, Content.y + line * RowStep, Content.w, RowHeight};
        const SDL_Color ink = choice(app, rect, focus_.id == id);
        const int right = rect.x + rect.w - 26, middle = rect.y + rect.h / 2;
        int room = rect.w - 52;
        if (value.empty()) {
            eye(app, {right - 78, middle - 24, 78, 48}, on, ink, focus_.id == id ? t.accent : t.card);
            room -= 78 + 14 + 16 + app.gfx.middle(on ? "Oui" : "Non", right - 78 - 14, middle, 18, ink, Align::Right, Plain);
        } else {
            room -= 24 + app.gfx.middle(value, right, middle, 38, focus_.id == id ? ink : t.action, Align::Right, Title, 330);
        }
        app.gfx.middle(label, rect.x + 26, rect.y + 22, 34, ink, Align::Left, Title, room);
        app.gfx.middle(detail, rect.x + 26, rect.y + 49, 18, ink, Align::Left, Plain, room);
        app.zone(rect, id);
    }

    Focus focus_{5};
};

}  // namespace

std::unique_ptr<Screen> makeHomeScreen() { return std::make_unique<HomeScreen>(); }
std::unique_ptr<Screen> makeBotsScreen() { return std::make_unique<BotsScreen>(); }
std::unique_ptr<Screen> makeHotseatScreen() { return std::make_unique<HotseatScreen>(); }
std::unique_ptr<Screen> makeAppearanceScreen() { return std::make_unique<AppearanceScreen>(); }
std::unique_ptr<Screen> makeSettingsScreen() { return std::make_unique<SettingsScreen>(); }
std::unique_ptr<Screen> makeCreditsScreen() { return std::make_unique<CreditsScreen>(); }
