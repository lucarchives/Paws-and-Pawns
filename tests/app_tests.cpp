// Pilote la vraie application sans écran : manette, tactile, dialogues, captures.
// usage: app_tests dossier_captures themes|jeu|entrainement|sons|bots|bilan|etude|lecons|seance|debuter|finales|progres|passages|divers [pseudo_chesscom]
// Le pseudo, avec « divers », active les tests réseau.
#include "app.hpp"
#include "bots.hpp"
#include "courses.hpp"
#include "endgames.hpp"
#include "famous_games.hpp"
#include "game_record.hpp"
#include "hunt.hpp"
#include "lang.hpp"
#include "live_review.hpp"
#include "openings.hpp"
#include "practice.hpp"
#include "puzzles.hpp"
#include "review.hpp"
#include "screens.hpp"
#include "theme.hpp"

#include <SDL.h>
#include <SDL_image.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace {

App* app = nullptr;
std::string captures, dataDirectory;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void wait(int milliseconds) {
    const Uint32 end = SDL_GetTicks() + milliseconds;
    // Sur une machine chargée, une seule image peut durer plus que l'attente demandée.
    int frames = 0;
    do {
        app->frame({});
        SDL_Delay(5);
    } while (++frames < 4 || static_cast<Sint32>(end - SDL_GetTicks()) > 0);
}

bool press(Action action) {
    Input input;
    input.action = action;
    const bool running = app->frame(input);
    if (running) app->frame({});
    return running;
}

void touch(int x, int y) {
    Input input;
    input.x = x;
    input.y = y;
    input.pressed = input.held = true;
    app->frame(input);
    input.pressed = input.held = false;
    input.released = input.tapped = true;
    app->frame(input);
    app->frame({});
}

void drag(int x, int y, int toX, int toY) {
    Input input;
    input.x = x;
    input.y = y;
    input.pressed = input.held = true;
    app->frame(input);
    input.pressed = false;
    input.x = toX;
    input.y = toY;
    app->frame(input);
    input.held = false;
    input.released = true;
    app->frame(input);
}

// Touche une zone par son numéro : la mise en page peut changer sans casser les tests.
void tap(int id) {
    const auto at = app->middleOf(id);
    require(at.has_value(), "zone absente : " + std::to_string(id));
    require(app->hit(at->x, at->y) == id, "zone recouverte : " + std::to_string(id));
    touch(at->x, at->y);
}
void tap(Action action) { tap(-static_cast<int>(action)); }

// Revient à la page d'avant, en répondant « Page précédente » si la sortie se confirme.
void back() {
    const bool asked = app->dialogOpen();
    press(Action::Back);
    if (asked || !app->dialogOpen()) return;
    press(Action::Down);
    press(Action::Confirm);
    app->frame({});
}

// Les entrées de l'accueil : la famille se déplie au premier appui.
enum Entry { Resume, BotGame, TwoPlayers, OnlineGame, Practise, Puzzles, Courses, Openings, ChessCom, Preferences, Today, Finals, Profile, Rewards, Abilities };
void openEntry(Entry entry) {
    if (!app->middleOf(entry)) {
        static const int family[] = {0, 0, 0, 0, 2, 2, 3, 3, 4, 6, 1, 2, 5, 5, 5};
        tap(100 + family[entry]);
    }
    if (entry != ChessCom && entry != Preferences && entry != Today) tap(entry);
}

int squareX(const std::string& square) { return (square[0] - 'a') * 90 + 45; }
int squareY(const std::string& square) { return ('8' - square[1]) * 90 + 45; }
void tapMove(const std::string& uci) {
    touch(squareX(uci.substr(0, 2)), squareY(uci.substr(0, 2)));
    touch(squareX(uci.substr(2)), squareY(uci.substr(2)));
    wait(220);
}

void dragMove(const std::string& uci) {
    drag(squareX(uci.substr(0, 2)), squareY(uci.substr(0, 2)), squareX(uci.substr(2)), squareY(uci.substr(2)));
}

// Relève les textes coupés, sortis de leur carte ou de l'écran, ou superposés.
std::vector<std::string> flaws;
void inspect(const std::string& name) {
    std::vector<Gfx::Drawn> drawn;
    app->gfx.audit = &drawn;
    app->frame({});
    app->gfx.audit = nullptr;
    const auto report = [&](const std::string& what) {
        const std::string line = language().code + std::string(" ") + name + " : " + what;
        if (std::find(flaws.begin(), flaws.end(), line) == flaws.end()) flaws.push_back(line);
    };
    for (std::size_t i = 0; i < drawn.size(); ++i) {
        const SDL_Rect& at = drawn[i].rect;
        const std::string& text = drawn[i].text;
        if (text.empty()) continue;
        if (at.x < 0 || at.y < 0 || at.x + at.w > 1280 || at.y + at.h > 726) report("hors écran « " + text + " »");
        if (drawn[i].cut) report("coupé « " + text + " »");
        if (text.find("{0}") != std::string::npos || text.find("{1}") != std::string::npos || text.find('|') != std::string::npos) report("gabarit non rempli « " + text + " »");
        // La dernière carte dessinée sous le début du texte.
        const SDL_Point start{at.x + 1, at.y + at.h / 2};
        const SDL_Rect* card = nullptr;
        for (std::size_t k = 0; k < i; ++k) {
            const SDL_Rect& other = drawn[k].rect;
            if (drawn[k].text.empty() && other.w > 60 && other.h > 20 && SDL_PointInRect(&start, &other)) card = &other;
        }
        if (card != nullptr && (at.x + at.w > card->x + card->w + 1 || at.y + at.h > card->y + card->h + 8)) report("déborde « " + text + " »");
        for (std::size_t k = 0; k < i; ++k) {
            const SDL_Rect& other = drawn[k].rect;
            SDL_Rect common;
            if (drawn[k].text.empty() || drawn[k].text == text || SDL_IntersectRect(&at, &other, &common) != SDL_TRUE ||
                common.w <= 4 || common.h <= std::min(at.h, other.h) * 2 / 5) continue;
            // Une fenêtre ouverte par-dessus cache le texte du dessous.
            const SDL_Point middle{common.x + common.w / 2, common.y + common.h / 2};
            const bool hidden = std::any_of(drawn.begin() + k, drawn.begin() + i, [&](const Gfx::Drawn& cover) {
                return cover.text.empty() && cover.rect.w > 60 && cover.rect.h > 20 && SDL_PointInRect(&middle, &cover.rect) == SDL_TRUE;
            });
            if (!hidden) report("superposés « " + drawn[k].text + " » / « " + text + " »");
        }
    }
}

// La page n'a-t-elle que cette couleur en ces points ?
bool shows(SDL_Color color, const std::vector<SDL_Point>& points) {
    const std::string path = captures + "/couleurs.png";
    require(app->gfx.screenshot(path), "capture des couleurs");
    SDL_Surface* const image = IMG_Load(path.c_str());
    require(image != nullptr, "capture relue");
    const bool all = std::all_of(points.begin(), points.end(), [&](const SDL_Point& at) {
        const int px = at.x * image->w / ScreenWidth, py = at.y * image->h / ScreenHeight;
        Uint32 value = 0;
        std::memcpy(&value, static_cast<const Uint8*>(image->pixels) + py * image->pitch + px * image->format->BytesPerPixel, image->format->BytesPerPixel);
        SDL_Color seen{};
        SDL_GetRGB(value, image->format, &seen.r, &seen.g, &seen.b);
        return seen.r == color.r && seen.g == color.g && seen.b == color.b;
    });
    SDL_FreeSurface(image);
    std::filesystem::remove(path);
    return all;
}

void shot(const std::string& name) {
    wait(230);
    wait(230);  // une première image lente ne doit pas figer le fondu
    inspect(name);
    require(app->gfx.screenshot(captures + "/" + name + ".png"), "capture " + name);
}

Screen* screen() { return app->top(); }

// Le bouton « Revoir les coups » n'existe qu'une fois l'analyse terminée.
void waitReview() {
    for (int i = 0; i < 900 && app->middleOf(1) == std::nullopt; ++i) wait(100);
    require(app->middleOf(1).has_value(), "le bilan doit se terminer");
}

// Les tuiles proposeraient sinon la partie laissée par le test précédent.
void forgetGames();

// Un double appui ne déclenche pas ce qui vient d'apparaître sous le doigt, et l'on sort d'un exercice par le menu.
void testDoubleTap() {
    Screen* const home = screen();
    app->sureTaps = true;
    app->push(makePuzzlesScreen());
    wait(600);
    const auto at = app->middleOf(0);
    require(at.has_value(), "le parcours est à portée");
    const auto twice = [](int x, int y) {
        touch(x, y);
        wait(60);
        touch(x, y);
    };
    twice(at->x, at->y);
    Screen* const path = screen();
    wait(600);
    require(screen() == path, "le deuxième appui n'ouvre rien de plus");
    app->sureTaps = false;
    press(Action::Back);
    tap(0);
    Screen* const inside = screen();
    require(inside != home, "une page s'ouvre");
    while (screen() != home) {
        press(Action::Back);
        if (app->dialogOpen()) app->home(), press(Action::Back);
        app->frame({});
    }
    // Un exercice ouvert depuis une page : rester, la page d'avant ou le menu.
    Puzzle puzzle;
    require(app->puzzles.read(0, puzzle), "un problème");
    app->push(makePuzzlesScreen());
    app->frame({});
    Screen* const before = screen();
    app->push(makePuzzlesScreen(std::vector<Puzzle>{puzzle}));
    wait(900);
    Screen* const exercise = screen();
    require(exercise != before, "un exercice s'ouvre");
    press(Action::Back);
    require(app->dialogOpen(), "quitter un exercice dit où l'on va");
    shot("10-quitter");
    press(Action::Confirm);
    require(!app->dialogOpen() && screen() == exercise, "rester ici");
    press(Action::Back);
    press(Action::Down);
    press(Action::Confirm);
    app->frame({});
    require(screen() == before, "page précédente");
    app->push(makePuzzlesScreen(std::vector<Puzzle>{puzzle}));
    wait(900);
    press(Action::Back);
    press(Action::Down);
    press(Action::Down);
    press(Action::Confirm);
    app->frame({});
    require(screen() == home, "menu principal");
}

void forgetGames() {
    for (const auto slot : {SavedGames::Bot, SavedGames::Hotseat, SavedGames::Training}) app->saved.forget(slot);
    app->frame({});  // l'accueil se redessine sans la partie en attente
}

void testHotseat() {
    Screen* const home = screen();
    openEntry(TwoPlayers);
    Screen* const setup = screen();
    require(setup != home, "la tuile doit ouvrir la préparation");
    tap(202);
    require(app->settings.hotseatSide == 2, "à deux, couleur au hasard");
    tap(200);
    shot("02-preparation-deux");
    press(Action::Plus);
    Screen* const game = screen();
    tapMove("e2e4");
    drag(squareX("e7"), squareY("e7"), squareX("e5"), squareY("e5"));
    wait(50);
    for (const char* move : {"g1f3", "b8c6", "f1b5", "a7a6", "b5c6", "d7c6"}) tapMove(move);
    press(Action::X);
    require(game->record()->size() == 7, "à deux, X annule un seul coup");
    tapMove("d7c6");
    require(game->record()->size() == 8, "le coup se rejoue après annulation");
    tap(Action::X);  // rappel « Annuler »
    require(game->record()->size() == 7, "le rappel touché annule le coup");
    tapMove("d7c6");
    // Revoir les coups d'avant ne les annule pas, et X ramène au dernier au lieu d'effacer.
    for (int i = 0; i < 3; ++i) press(Action::L);
    require(game->record()->view() == 5 && game->record()->size() == 8, "L revoit les coups sans les annuler");
    shot("03-coups-precedents");
    press(Action::R);
    require(game->record()->view() == 6, "R avance d'un coup");
    press(Action::X);
    require(game->record()->size() == 8 && game->record()->atEnd(), "X revient au dernier coup, sans rien annuler");
    press(Action::L);
    press(Action::Left);  // au dernier coup, elle déplace le curseur
    require(game->record()->view() == 6, "dans les coups passés, la gauche recule aussi");
    touch(squareX("d2"), squareY("d2"));
    require(game->record()->size() == 8 && game->record()->atEnd(), "toucher l'échiquier revient à la partie");
    touch(squareX("f3"), squareY("f3"));
    shot("03-partie-a-deux");
    press(Action::Back);  // désélectionne seulement
    require(screen() == game, "B doit d'abord annuler la sélection");
    press(Action::Back);
    shot("04-confirmation");
    press(Action::Confirm);  // « Continuer à jouer » par défaut
    require(screen() == game, "la réponse par défaut doit garder la partie");
    press(Action::Back);
    press(Action::Right);
    press(Action::Confirm);
    require(screen() == home, "la confirmation doit ramener à l'accueil");
}

// Une manette par joueur : chacun ne joue qu'à son tour, le tactile reste ouvert à tous.
void testTwoPads() {
    forgetGames();
    Screen* const home = screen();
    openEntry(TwoPlayers);
    tap(301);
    require(app->settings.twoPads, "choix des deux Joy-Con");
    shot("02-preparation-joycons");
    press(Action::Plus);
    require(app->padsReady() && screen()->twoPads(), "manettes attribuées");
    const auto pad = [](int player, std::initializer_list<Action> actions) {
        for (const Action action : actions) {
            Input input;
            input.player = player;
            input.action = action;
            app->frame(input);
        }
        wait(220);
    };
    const GameRecord& record = *screen()->record();
    pad(2, {Action::Confirm, Action::Up, Action::Up, Action::Confirm});
    require(record.size() == 0, "le joueur 2 ne joue pas les Blancs");
    pad(1, {Action::Confirm, Action::Up, Action::Up, Action::Confirm});  // e2-e4
    require(record.size() == 1 && record.sans()[0] == "e4", "le joueur 1 ouvre");
    pad(1, {Action::Up, Action::Up, Action::Up, Action::Confirm, Action::Down, Action::Down, Action::Confirm});
    require(record.size() == 1, "le joueur 1 attend son tour");
    pad(2, {Action::Up, Action::Up, Action::Up, Action::Confirm, Action::Down, Action::Down, Action::Confirm});  // e7-e5
    require(record.size() == 2 && record.sans()[1] == "e5", "le joueur 2 répond");
    shot("03-deux-joycons");
    tapMove("g1f3");
    require(record.size() == 3, "le tactile reste actif");
    pad(1, {Action::X});
    require(record.size() == 2, "annulation à la manette");
    pad(2, {Action::Back});
    require(app->dialogOpen(), "chacun peut demander à quitter");
    pad(2, {Action::Right, Action::Confirm});
    require(screen() == home && !app->padsReady(), "les Joy-Con sont rendus à la sortie");
    app->settings.twoPads = false;
}

// Choix du mode et du temps, puis pendule, Chess960 et défaite au temps.
void testPaces() {
    forgetGames();
    Screen* const home = screen();
    openEntry(TwoPlayers);
    Screen* const setup = screen();
    tap(400);
    require(screen() != setup, "le type de partie s'ouvre");
    shot("08-type-classique");
    press(Action::Down);
    for (int i = 0; i < 2; ++i) press(Action::Right);
    press(Action::Confirm);
    require(app->settings.hotseatPace.clock == 3, "10 minutes, à la manette");
    tap(Pace::Blitz);
    tap(11);
    require(app->settings.hotseatPace.mode == Pace::Blitz && app->settings.hotseatPace.blitz == 1, "blitz, 3 minutes et 2 secondes");
    shot("08-type-blitz");
    tap(100);
    require(screen() == setup, "Valider revient à la préparation");
    shot("08-preparation-blitz");
    press(Action::Plus);
    for (const char* move : {"e2e4", "e7e5"}) tapMove(move);
    wait(1200);
    shot("08-partie-blitz");
    press(Action::Back);
    press(Action::Right);
    press(Action::Confirm);
    require(screen() == home, "retour à l'accueil");

    forgetGames();
    app->settings.hotseatPace = {Pace::Chess960, 0, 0};
    openEntry(TwoPlayers);
    press(Action::X);
    shot("08-type-960");
    back();
    press(Action::Plus);
    require(screen()->record()->keyAt(0) != chess::positionKey(chess::initialPosition()), "position de départ mélangée");
    shot("08-partie-960");
    press(Action::Plus);
    require(screen() == home, "partie sans coup : pas de confirmation");
    app->settings.hotseatPace = {};

    // Roque en touchant la tour, même voisine du roi, puis en visant la case d'arrivée.
    GameSetup castling;
    castling.bot = false;
    castling.chess960 = true;
    castling.start = chess::positionFromFen("1rk4r/pppppppp/8/8/8/8/PPPPPPPP/1RK4R w HBhb - 0 1");
    app->push(makeGameScreen(castling));
    wait(250);
    tapMove("c1b1");
    require(screen()->record()->size() == 1 && screen()->record()->sans()[0] == "O-O-O", "grand roque sur la tour voisine");
    drag(squareX("c8"), squareY("c8"), squareX("g8"), squareY("g8"));
    wait(250);
    require(screen()->record()->size() == 2 && screen()->record()->sans()[1] == "O-O", "petit roque par la case d'arrivée");
    shot("08-roques-960");
    app->push(makeReviewScreen({*screen()->record(), {"Blancs", "", ""}, {"Noirs", "", ""}, "", false}));
    wait(100);
    waitReview();
    shot("08-bilan-960");
    back();
    press(Action::X);
    press(Action::X);
    require(screen()->record()->size() == 0 && screen()->record()->shown().squares[2].type == chess::PieceType::King, "roque annulé");
    app->pop();
    app->frame({});

    // Le bot tient la cadence, puis le joueur laisse filer son temps.
    GameSetup hurried;
    hurried.opponent = "caissa";
    hurried.seconds = 4;
    hurried.chess960 = true;
    hurried.startNumber = 1;
    hurried.start = chess::chess960Position(1);
    app->push(makeGameScreen(hurried));
    wait(250);
    tapMove("a2a3");
    for (int i = 0; i < 40 && screen()->record()->size() < 2; ++i) wait(50);
    require(screen()->record()->size() == 2, "le bot répond avant la fin de son temps");
    wait(1000);
    shot("08-temps-court");
    wait(3600);
    shot("08-temps-ecoule");
    Screen* const over = screen();
    press(Action::X);
    require(screen() != over, "bilan d'une partie perdue au temps");
    waitReview();
    back();
    tapMove("b2b3");
    require(screen()->record()->size() == 2, "plus de coup après la chute du drapeau");
    Screen* const lost = screen();
    press(Action::Confirm);
    require(screen() != lost && screen()->record()->size() <= 1, "revanche");
    require(screen()->record()->keyAt(0) != chess::positionKey(chess::chess960Position(1)), "nouveau tirage à la revanche");
    app->pop();
    app->frame({});
    require(screen() == home, "retour à l'accueil");
}

void testResign() {
    forgetGames();
    Screen* const home = screen();
    openEntry(TwoPlayers);
    press(Action::Plus);
    Screen* const game = screen();
    press(Action::Minus);
    require(!app->dialogOpen(), "rien à abandonner avant le premier coup");
    tapMove("e2e4");
    press(Action::Minus);
    require(app->dialogOpen(), "l'abandon demande confirmation");
    shot("09-abandon");
    press(Action::Confirm);
    tapMove("e7e5");
    require(game->record()->size() == 2, "la réponse par défaut continue la partie");
    press(Action::Minus);
    press(Action::Right);
    press(Action::Confirm);
    shot("09-abandonnee");
    wait(1500);  // l'affiche de fin est là, même sur une machine rapide : on la referme pour toucher le plateau
    press(Action::Y);
    tapMove("g1f3");
    require(screen() == game, "la partie finie reste affichée");
    require(game->record()->size() == 2, "plus de coup après l'abandon");
    press(Action::Back);
    require(screen() == home, "partie finie : pas de confirmation");

    // Contre un bot, depuis la question de sortie.
    GameSetup setup;
    setup.opponent = "nora";
    app->push(makeGameScreen(setup));
    wait(250);
    tapMove("e2e4");
    press(Action::Plus);
    shot("09-quitter");
    press(Action::Left);
    press(Action::Confirm);
    require(app->dialogOpen(), "l'abandon se confirme aussi ici");
    shot("09-abandon-bot");
    press(Action::Right);
    press(Action::Confirm);
    shot("09-abandon-bot-fini");
    Screen* const over = screen();
    press(Action::X);
    require(screen() != over, "bilan après un abandon");
    waitReview();
    back();
    back();
    require(screen() == home, "retour à l'accueil");
}

void testResume() {
    forgetGames();
    Screen* const home = screen();
    // À deux, avec pendule : quitter garde la partie, la tuile la rend.
    GameSetup two;
    two.bot = false;
    two.seconds = 300;
    app->push(makeGameScreen(two));
    wait(250);
    for (const char* move : {"e2e4", "e7e5", "g1f3"}) tapMove(move);
    press(Action::Back);
    press(Action::Down);
    press(Action::Confirm);
    require(screen() == home, "quitter ramène à l'accueil");
    shot("10-accueil-reprise");
    openEntry(TwoPlayers);
    require(app->dialogOpen(), "la partie en attente est proposée");
    shot("10-reprendre");
    press(Action::Confirm);
    wait(100);
    require(screen()->record() != nullptr && screen()->record()->size() == 3, "la partie reprend au même coup");
    shot("10-reprise");
    tapMove("b8c6");
    require(screen()->record()->size() == 4, "la partie reprise se joue");
    press(Action::X);
    press(Action::X);
    require(screen()->record()->size() == 2, "et s'annule");
    // Fermeture brutale : le fichier suffit.
    SavedGames reread;
    reread.load((std::filesystem::temp_directory_path() / "pawsandpawns-tests-jeu").string());
    require(reread.at(SavedGames::Hotseat) && reread.at(SavedGames::Hotseat)->record.size() == 2, "partie gardée sur la carte à chaque coup");
    press(Action::Minus);
    press(Action::Right);
    press(Action::Confirm);
    require(!app->saved.at(SavedGames::Hotseat), "une partie abandonnée ne se reprend pas");
    press(Action::Back);
    require(screen() == home, "retour à l'accueil");

    // Contre un bot : le bouton de l'accueil change, et une nouvelle partie remplace l'ancienne.
    GameSetup setup;
    setup.opponent = "nora";
    app->push(makeGameScreen(setup));
    wait(250);
    tapMove("e2e4");
    press(Action::Plus);
    press(Action::Down);
    press(Action::Confirm);
    require(app->saved.at(SavedGames::Bot).has_value(), "partie contre un bot gardée");
    shot("10-accueil-bot");
    tap(Resume);
    wait(100);
    require(screen()->record() != nullptr && screen()->record()->size() >= 1, "le bouton de l'accueil reprend aussitôt");
    press(Action::Plus);
    press(Action::Down);
    press(Action::Confirm);
    openEntry(BotGame);
    require(app->dialogOpen(), "nouvelle partie : le choix est proposé");
    press(Action::Right);
    press(Action::Confirm);
    require(!app->dialogOpen() && screen() != home, "une nouvelle partie passe par le choix du bot");
    app->frame({});
    press(Action::Confirm);
    wait(100);
    require(screen()->record() != nullptr && screen()->record()->size() == 0, "nouvelle partie");
    require(!app->saved.at(SavedGames::Bot), "l'ancienne est remplacée");
    press(Action::Back);
    require(!app->dialogOpen(), "rien de joué : on sort sans question");
    press(Action::Back);
    require(screen() == home, "retour à l'accueil");
}

void testFoolsMate() {
    forgetGames();
    openEntry(TwoPlayers);
    press(Action::Plus);
    for (const char* move : {"f2f3", "e7e5", "g2g4", "d8h4"}) tapMove(move);
    shot("05-mat");
    Screen* const game = screen();
    press(Action::X);
    require(screen() != game, "X ouvre le bilan d'une partie finie");
    waitReview();
    shot("27-bilan-court");
    back();
    back();
    require(screen() != game, "retour à l'accueil");
}

void testBotGame() {
    forgetGames();
    Screen* const home = screen();
    app->settings.botColor = 0;
    openEntry(BotGame);
    require(screen() != home, "le choix du bot s'ouvre");
    shot("06-bots");
    tap(17);  // Caïssa
    require(app->settings.bot == "caissa", "toucher un portrait le sélectionne");
    shot("06-bots-maitre");
    for (const auto& [key, place] : {std::pair{"ines", 7}, std::pair{"caissa", 17}}) {
        tap(place);
        require(app->settings.bot == key, "sélection du bot");
        press(Action::Plus);
        tapMove("d2d4");
        wait(3500);
        tapMove("c2c4");
        wait(3500);
        shot(std::string("07-contre-") + key);
        const std::size_t before = screen()->record()->size();
        press(Action::X);
        require(before % 2 == 1 || screen()->record()->size() == before - 2, "contre un bot, X annule le coup et la réponse");
        press(Action::L);
        press(Action::Plus);
        press(Action::Right);
        press(Action::Confirm);
        forgetGames();
    }
    press(Action::R);
    require(app->settings.bot == "morphy@1600", "R ouvre les grands joueurs");
    shot("06-bots-joueurs");
    for (int i = 0; i < 16; ++i) if (std::string(famousPlayers()[i].key) == "tal") tap(i);
    require(app->settings.bot == "tal@1600", "toucher un grand joueur le sélectionne");
    tap(303);
    require(app->settings.bot == "tal@2600", "choix de la force");
    shot("06-bots-tal");
    app->settings.botColor = 0;
    press(Action::Plus);
    tapMove("d2d4");
    wait(1500);
    require(screen()->record()->size() == 2 && screen()->record()->moves()[1].to == 45, "Tal répond 1...Cf6");
    tapMove("b1c3");  // hors répertoire : Stockfish, départagé par le style
    wait(6000);
    require(screen()->record()->size() == 4, "le grand joueur répond hors de son répertoire");
    shot("07-contre-tal");
    press(Action::Plus);
    press(Action::Right);
    press(Action::Confirm);
    forgetGames();
    back();
    require(screen() == home, "retour à l'accueil après un grand joueur");
    shot("01-accueil-tal");
    openEntry(BotGame);
    press(Action::L);
    require(app->settings.bot == "malo", "retour aux bots");
    back();
    require(screen() == home, "retour à l'accueil après les bots");
}

// Partie de l'Opéra, Morphy 1858 : contient des brillants connus et des erreurs.
void testReview() {
    Screen* const home = screen();
    ReviewSetup setup;
    for (const chess::Move& move : chess::parsePgn("1. e4 e5 2. Nf3 d6 3. d4 Bg4 4. dxe5 Bxf3 5. Qxf3 dxe5 6. Bc4 Nf6 7. Qb3 Qe7 8. Nc3 c6 "
             "9. Bg5 b5 10. Nxb5 cxb5 11. Bxb5+ Nbd7 12. O-O-O Rd8 13. Rxd7 Rxd7 14. Rd1 Qe6 15. Bxd7+ Nxd7 16. Qb8+ Nxb8 17. Rd8#").moves) {
        setup.record.play(move);
    }
    setup.white = {"Morphy", "", ""};
    setup.black = {"Brunswick", "", ""};
    setup.outcome = "Échec et mat, les Blancs gagnent";
    app->push(makeReviewScreen(setup));
    wait(600);
    shot("28-bilan-analyse");
    waitReview();
    shot("29-bilan");
    press(Action::Confirm);
    for (int i = 0; i < 25; ++i) press(Action::R);
    wait(500);
    shot("30-bilan-brillant");
    press(Action::ZL);
    // 9...b5, une faute.
    for (int i = 0; i < 18; ++i) press(Action::R);
    require(app->middleOf(2).has_value(), "un coup se rejoue autrement");
    wait(500);
    shot("31-bilan-erreur");
    press(Action::Minus);
    const GameRecord* line = screen()->record();
    require(line->size() == 0 && line->at(0).sideToMove == chess::Color::Black, "réessayer : le coup de la partie est repris");
    press(Action::X);
    shot("32-bilan-reessayer");
    // Le deuxième appui montre la flèche du meilleur coup, sans le jouer ; un troisième n'y change rien.
    wait(500);
    const auto hints = [&] { return std::count(app->audio.heard.begin(), app->audio.heard.end(), "indice"); };
    const auto before = hints();
    press(Action::X);
    shot("32-bilan-fleche");
    require(hints() == before + 1 && line->size() == 0, "le deuxième indice montre la flèche");
    wait(500);
    press(Action::X);
    require(hints() == before + 1 && line->size() == 0, "un troisième indice ne fait rien de plus");
    // Un autre coup que celui de la partie : Stockfish répond, et tout se reprend.
    tapMove("a7a6");
    require(line->size() == 1, "un autre coup se joue pendant le bilan");
    for (int i = 0; i < 300 && line->size() < 2; ++i) wait(100);
    require(line->size() == 2, "Stockfish répond à l'autre coup");
    wait(3000);
    shot("32-bilan-autre-coup");
    press(Action::Minus);
    require(line->size() == 0, "annuler reprend le coup et sa réponse");
    back();
    require(screen()->record()->size() == 33, "retour à la partie");
    // Déplacer une pièce suffit ; le coup de la partie, lui, la fait avancer.
    press(Action::ZL);
    tapMove("e2e4");
    require(screen()->record()->size() == 33 && screen()->record()->view() == 1, "le coup de la partie avance");
    press(Action::ZL);
    tapMove("d2d4");
    require(screen()->record()->size() == 1, "une pièce déplacée ouvre une autre suite");
    back();
    press(Action::Down);
    back();
    press(Action::Back);
    require(screen() == home && !app->dialogOpen(), "sortie du bilan");
    // Quitter pendant l'analyse ne doit ni bloquer ni planter.
    app->push(makeReviewScreen(setup));
    wait(200);
    back();
    require(screen() == home, "annulation de l'analyse");
    // Le premier bilan d'une partie contre un bot dit quoi travailler ; le relire n'ajoute rien.
    FinishedGame played;
    played.opponent = "malo";
    played.date = "2026-12-10";
    played.start = chess::toFen(chess::initialPosition());
    played.result = chess::Result::WhiteWins;
    played.reason = chess::EndReason::Checkmate;
    for (const chess::Move& move : setup.record.moves()) played.moves += (played.moves.empty() ? "" : " ") + chess::toUci(move);
    setup.game = app->history.add(played);
    setup.mine = chess::Color::White;
    app->settings.themeResults.clear();
    for (const bool first : {true, false}) {
        const auto known = app->settings.themeResults;
        app->push(makeReviewScreen(setup));
        wait(100);
        waitReview();
        const auto& results = app->settings.themeResults;
        require((results != known) == first, first ? "le bilan nourrit « À travailler »" : "une seule fois par partie");
        for (const auto& [theme, outcomes] : results) if (first) std::cout << "  " << theme << " : " << outcomes << '\n';
        require(results.count("mateIn1") > 0 && results.at("mateIn1").back() == '1', "le mat final est compté");
        app->pop();
        app->frame({});
    }
}

void testPuzzles() {
    openEntry(Puzzles);
    shot("08-problemes");
    Screen* const menu = screen();
    press(Action::Confirm);
    require(screen() != menu, "le parcours s'ouvre");
    app->settings.pathStars = "3323231";
    press(Action::R);
    press(Action::L);
    shot("08-parcours");
    app->settings.pathStars.clear();
    Screen* const path = screen();
    press(Action::Left);
    tap(0);  // niveau 1
    press(Action::Plus);
    require(screen() != path, "un niveau se lance");
    wait(1300);
    shot("08-parcours-probleme");
    for (int i = 0; i < 5; ++i) {  // solutions demandées : aucun réussi du premier coup
        wait(1200);
        press(Action::Y);
        if (i == 4) shot("08-parcours-fin");
        press(Action::Confirm);
    }
    shot("08-parcours-resultat");
    require(app->settings.levelStars(0) == 0, "niveau raté");
    press(Action::Right);
    press(Action::Confirm);
    require(screen() == path, "retour au parcours");
    back();
    const int failed = app->settings.puzzlesFailed;
    const int solved = app->settings.puzzlesSolved;
    press(Action::R);  // onglet « Mats »
    shot("09-mats");
    tap(0);  // « Mat en 1 »
    wait(1300);
    shot("09-probleme");
    press(Action::X);
    shot("10-indice");
    require(app->settings.puzzlesFailed == failed + 1, "un indice compte comme un échec");
    const std::size_t asked = screen()->record()->size();
    press(Action::X);
    press(Action::X);
    wait(300);
    require(screen()->record()->size() == asked, "un indice redemandé ne joue pas la solution");
    press(Action::Y);
    wait(300);
    require(screen()->record()->size() > asked, "la solution se demande avec Y");
    shot("11-resolu");
    require(app->settings.puzzlesSolved == solved, "un problème aidé n'est pas compté réussi");
    press(Action::Confirm);
    wait(1200);
    press(Action::Y);
    back();
    press(Action::L);
    back();
}

void testOpenings() {
    Screen* const home = screen();
    openEntry(Openings);
    shot("12-ouvertures");
    Screen* const list = screen();
    // Trier par difficulté, puis n'afficher que les faciles.
    press(Action::Minus);
    shot("12-ouvertures-trier");
    back();
    require(screen() == list, "B referme le tri");
    press(Action::Down);
    press(Action::Up);
    press(Action::Confirm);
    Screen* const family = screen();
    require(family != list, "une ouverture se déplie");
    shot("13-variantes");
    for (int i = 0; i < 8; ++i) press(Action::Down);
    shot("13-variantes-sans-lecon");
    press(Action::Confirm);
    require(screen() != family, "une réponse sans leçon s'explore");
    shot("13-variante-exploree");
    back();
    for (int i = 0; i < 8; ++i) press(Action::Up);
    press(Action::Confirm);
    Screen* const guide = screen();
    require(guide != family, "la leçon guidée s'ouvre");
    shot("14-lecon-intro");
    const GameRecord& line = *guide->record();
    press(Action::R);
    press(Action::Confirm);  // au tour de l'adversaire : on choisit sa réponse
    shot("14-lecon-reponses");
    const std::size_t before = line.view();
    press(Action::Confirm);
    require(screen() == guide && line.view() == before + 1, "la réponse de la leçon continue la leçon");
    press(Action::X);
    require(screen() != guide, "X explore depuis la leçon");
    shot("14-lecon-exploration");
    back();
    require(screen() == guide, "retour à la leçon");
    press(Action::L);
    press(Action::Confirm);
    press(Action::Down);
    press(Action::Confirm);
    require(screen() != guide, "une autre réponse ouvre sa variante");
    shot("14-lecon-variante");
    back();
    require(screen() == guide && line.view() == before, "la leçon n'a pas bougé");
    back();
    // Un coup joué sur l'échiquier à la place de l'adversaire.
    const chess::Move other = app->openings.continuations(line.shown())[1].move;
    const chess::Move own = line.moves()[line.view()];
    const chess::Move tried = other == own ? app->openings.continuations(line.shown())[0].move : other;
    tapMove(chess::toUci(tried));
    require(screen() != guide, "jouer pour l'adversaire montre sa variante");
    back();
    while (!line.atEnd()) press(Action::R);
    shot("14-lecon-fin");
    press(Action::Confirm);
    require(screen() != guide, "la fin de la leçon mène à l'entraînement");
    back();
    if (screen() != family) back();
    require(screen() == family, "retour aux variantes");
    app->push(makeLessonScreen(openingLessons().front()));
    wait(800);
    tapMove("d2d4");  // mauvais coup volontaire : la leçon commence par e4
    shot("15-lecon-erreur");
    tapMove("e2e4");
    wait(700);
    tapMove("g1f3");
    wait(700);
    shot("16-lecon-entrainement");
    back();
    back();
    require(screen() == list, "retour aux ouvertures");
    press(Action::R);
    shot("12-ouvertures-noirs");
    press(Action::R);
    shot("12-ouvertures-joueurs");
    press(Action::Right);
    press(Action::Confirm);
    shot("13-joueur");
    press(Action::Confirm);
    require(screen() != list, "un grand joueur ouvre sa leçon");
    back();
    press(Action::Confirm);
    press(Action::Down);
    press(Action::Down);
    press(Action::Confirm);
    require(isPlayerKey(app->settings.bot) && screen() != list, "jouer contre son style mène au choix de l'adversaire");
    back();
    require(screen() == list, "retour à la liste des joueurs");
    app->settings.bot = "malo";
    press(Action::X);
    shot("17-explorateur");
    back();
    back();
    require(screen() == home, "retour à l'accueil");
}

// Tous les états de la mise à jour, avec des réponses simulées.
void updateStates(const std::string& prefix) {
    Updater& updater = app->updater;
    for (int i = 0; i < 200 && updater.busy(); ++i) wait(20);
    shot(prefix + "echec");  // les tests tournent sans réseau
    require(updater.state() == Updater::State::Failed, "sans réseau, la mise à jour le dit");
    const auto answer = [](const char* version) {
        return HttpResponse{200, std::string(R"({"tag_name":"V)") + version + R"(","assets":[{"name":"PawsAndPawns-99.0.0.zip","size":9355304,"browser_download_url":"https://github.com/lucarchives/Paws-and-Pawns/releases/download/V99.0.0/PawsAndPawns-99.0.0.zip"}]})", ""};
    };
    updater.checked(answer("1.0.0"));
    shot(prefix + "a-jour");
    updater.checked(answer("99.0.0"));
    shot(prefix + "disponible");
    press(Action::Confirm);
    require(updater.state() == Updater::State::Available, "un ordinateur ne se remplace pas tout seul");
    for (const char* error : {"Trop de demandes, réessayez dans une heure", "Réponse de GitHub illisible", "Téléchargement incomplet", "Le fichier de mise à jour est abîmé",
                              "Cette version n'a pas encore son fichier. Réessayez plus tard.", "Écriture impossible : vérifiez la place libre sur la carte SD"}) {
        updater.checked({0, "", error});
        inspect(error);
    }
}

// Effets et musique se règlent séparément : à la manette, au doigt, et les volumes sont enregistrés.
void testVolumes() {
    Settings& s = app->settings;
    const auto kept = [] {
        Settings read;
        read.load(app->settings.directory());
        return std::pair{read.effects, read.music};
    };
    require(s.effects == 6 && s.music == 6, "volumes de départ");
    tap(1);  // toucher la ligne passe au volume suivant
    require(s.effects == 7 && s.music == 6, "un appui règle les effets seuls");
    require(app->audio.heard.back() == "pose", "le nouveau volume s'entend");
    press(Action::Left);
    press(Action::Left);
    require(s.effects == 5 && s.music == 6, "gauche baisse les effets");
    tap(210);
    require(s.effects == 5 && s.music == 10, "une jauge règle la musique seule");
    press(Action::Right);
    require(s.music == 10, "pas plus fort que dix");
    press(Action::Confirm);
    require(s.music == 0, "après le plus fort, la musique se coupe");
    press(Action::Left);
    require(s.music == 0 && kept() == std::pair{5, 0}, "volumes enregistrés");
    shot("18-volumes");
    tap(101);
    tap(101);
    require(s.effects == 0, "toucher deux fois le premier cran coupe les effets");
    shot("18-volumes-coupes");
    tap(106);
    tap(206);
    require(s.effects == 6 && s.music == 6 && kept() == std::pair{6, 6}, "volumes rétablis");
    // Un fichier du temps des cinq barres garde le même niveau.
    const std::string old = app->settings.directory() + "/anciens-volumes";
    std::filesystem::create_directories(old);
    std::ofstream(old + "/reglages.ini") << "effets=3\nmusique=5\n";
    Settings read;
    read.load(old);
    require(read.effects == 6 && read.music == 10, "anciens volumes convertis");
}

void testSettings() {
    const std::string before = app->settings.language;
    openEntry(Preferences);
    Screen* const settings = screen();
    shot("18-reglages");
    press(Action::Confirm);  // la langue vient en premier
    shot("18-langues");
    press(Action::Down);
    press(Action::Confirm);
    require(!app->settings.language.empty() && app->settings.language != before, "choix d'une autre langue");
    app->settings.language = before;
    app->applyLanguage();
    if (screen() != settings) press(Action::Back);
    testVolumes();
    // La dernière ligne : la page de bienvenue et les crédits, côte à côte.
    for (int i = 0; i < 9; ++i) press(Action::Down);
    press(Action::Left);
    press(Action::Confirm);
    require(screen() != settings, "la page de bienvenue se revoit en bas des réglages");
    press(Action::Back);
    require(screen() == settings, "et ramène aux réglages");
    press(Action::Right);
    press(Action::Confirm);
    require(screen() != settings, "les crédits s'ouvrent en bas des réglages");
    shot("18-credits");
    press(Action::Back);
    app->push(makeUpdateScreen());
    app->frame({});
    updateStates("18-maj-");
    press(Action::Back);
    require(screen() == settings, "retour aux réglages");
    press(Action::R);
    require(screen() != settings, "R passe à l'onglet Apparence");
    tap(400);
    shot("18-reglages-general");
    tap(401);
    shot("19-apparence");
    // Chaque robe, chaque plateau et chaque jeu de pièces au moins une fois.
    const std::size_t looks = std::max({themes().size(), boardStyles().size(), pieceSets().size()});
    for (std::size_t i = 0; i < looks; ++i) {
        tap(static_cast<int>(i % themes().size()));
        tap(100 + static_cast<int>(i % boardStyles().size()));
        tap(200 + static_cast<int>(i % pieceSets().size()));
        require(app->settings.theme == themes()[i % themes().size()].key && app->settings.board == boardStyles()[i % boardStyles().size()].key &&
                app->settings.pieces == pieceSets()[i % pieceSets().size()].key, "choix au doigt");
        shot("19-apparence-" + std::to_string(i));
    }
    // Chats contre souris, jusqu'au mat ; puis des souris des deux côtés.
    GameRecord mate;
    for (const chess::Move& move : chess::parsePgn("e4 e5 Bc4 Nc6 Qh5 Nf6 Qxf7#").moves) mate.play(move);
    for (const char* set : {"duel", "souris"}) {
        app->settings.theme = themes().front().key;
        app->settings.board = boardStyles().front().key;
        app->settings.pieces = set;
        app->applyTheme();
        app->applySkin();
        shot(std::string("19-pieces-") + set);
        app->push(makeExplorerScreen(nullptr, mate.size(), nullptr, mate));
        app->frame({});
        shot(std::string("19-plateau-") + set);
        app->pop();
        app->frame({});
    }
    // Les signes du plateau suivent les pièces : cases où aller, prises, échec ; clair et sombre.
    for (const char* set : {"chats", "duel", "souris", "classique", "bois"}) {
        app->settings.pieces = set;
        app->applySkin();
        for (const bool black : {false, true}) {
            const std::string piece = black ? "f6" : "f3";
            GameSetup two;
            two.bot = false;
            two.start = chess::positionFromFen(black ? "4k3/2p2p2/1p1b1n2/3p4/2P1P3/2N2Q2/5P2/4K2R b - - 0 1" : "4k3/2p2p2/1p1b1n2/3p4/2P1P3/2N2Q2/5P2/4K2R w - - 0 1");
            app->push(makeGameScreen(two));
            wait(20);
            touch(squareX(piece), squareY(piece));
            shot(std::string("19-signes-") + set + (black ? "-noirs" : "-blancs"));
            touch(squareX(piece), squareY(piece));
            if (!black) {
                tapMove("h1h8");
                wait(400);
                shot(std::string("19-signes-") + set + "-echec");
            }
            forgetGames();
            press(Action::Plus);
            press(Action::Right);
            press(Action::Confirm);
        }
    }
    tap(0);
    tap(100);
    tap(200);
    press(Action::Back);
}

void testOnlineScreens(const std::string& user) {
    openEntry(OnlineGame);
    shot("20-lichess");
    press(Action::Back);
    openEntry(ChessCom);
    shot("21-chesscom-accueil");
    press(Action::Back);
    if (user.empty()) return;
    app->settings.chesscomUser = user;
    openEntry(ChessCom);
    for (int i = 0; i < 100 && app->chesscom.games().empty(); ++i) wait(200);
    require(!app->chesscom.games().empty(), "parties chess.com absentes : " + app->chesscom.error());
    shot("22-chesscom-profil");
    press(Action::Confirm);
    for (int i = 0; i < 15; ++i) press(Action::R);
    shot("23-chesscom-partie");
    press(Action::Plus);
    waitReview();
    shot("33-chesscom-bilan");
    press(Action::Confirm);
    press(Action::Down);
    wait(500);
    shot("34-chesscom-coup");
    press(Action::Back);
    press(Action::Back);
    press(Action::Back);
    press(Action::Back);
    openEntry(Puzzles);
    Screen* const puzzles = screen();
    press(Action::L);
    tap(100);  // problème du jour
    require(screen() != puzzles, "le problème du jour s'ouvre");
    for (int i = 0; i < 100 && app->chesscom.loading(); ++i) wait(100);
    wait(500);
    require(app->chesscom.error().empty(), "problème du jour : " + app->chesscom.error());
    shot("24-chesscom-probleme");
    press(Action::Back);
    press(Action::R);
    press(Action::Back);
}

// Vrais problèmes et exercices de Lichess, sans compte.
void testLichessLibrary() {
    Screen* const home = screen();
    const auto loaded = [&] {
        const std::string empty = chess::positionKey(chess::initialPosition());
        for (int i = 0; i < 200 && app->library.error().empty(); ++i) {
            wait(100);
            const GameRecord* record = screen()->record();
            if (record != nullptr ? record->keyAt(0) != empty : !app->library.loading() && i > 3) break;
        }
        wait(100);
        require(app->library.error().empty(), "Lichess : " + app->library.error());
    };
    app->push(makePuzzleScreen(PuzzleSource::LichessDaily, {}));
    wait(100);
    loaded();
    shot("60-lichess-du-jour");
    press(Action::Back);
    app->push(makePuzzleScreen(PuzzleSource::Lichess, "fork"));
    wait(100);
    loaded();
    shot("61-lichess-fourchette");
    press(Action::Back);
    app->push(makeStudiesScreen());
    app->frame({});
    shot("62-lichess-series");
    // Un exercice joué jusqu'au bout avec l'aide.
    app->push(makePracticeScreen(practiceStudies()[1]));
    wait(100);
    loaded();
    shot("63-lichess-exercice");
    LiveReview guide;
    const GameRecord& record = *screen()->record();
    const std::string start = record.keyAt(0);
    for (int i = 0; i < 400 && app->settings.coursesDone.empty(); ++i) {
        guide.update(record, app->openings, false);
        const Evaluation* now = guide.position(record.size());
        if (record.size() % 2 == 0 && now != nullptr && now->best && record.keyAt(0) == start) {
            const bool flipped = record.at(0).sideToMove == chess::Color::Black;
            for (const int square : {now->best->from, now->best->to}) {
                const int file = flipped ? 7 - square % 8 : square % 8, rank = flipped ? square / 8 : 7 - square / 8;
                touch(file * 90 + 45, rank * 90 + 45);
            }
        }
        wait(100);
    }
    require(!app->settings.coursesDone.empty(), "exercice Lichess réussi");
    shot("64-lichess-reussi");
    press(Action::Back);
    press(Action::Back);
    require(screen() == home, "retour à l'accueil");
}

void testOnlineGame() {
    Screen* const home = screen();
    lichess::JsonValue event;
    std::string error;
    require(lichess::parseJson(R"({"white":{"name":"Alice","rating":1510},"black":{"name":"Bruno","rating":1495},
        "state":{"moves":"e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5c6 d7c6","wtime":512000,"btime":498000,"status":"started","bdraw":true}})", event, error), error);
    app->online.game.id = "essai";
    require(app->online.game.sync(event, true, SDL_GetTicks(), error), error);
    require(!app->dialogOpen(), "aucune fenêtre ne doit traîner");
    app->push(makeOnlineGameScreen());
    wait(50);
    shot("25-partie-en-ligne");
    press(Action::Minus);
    shot("26-abandon");
    press(Action::Back);
    press(Action::Back);
    press(Action::Right);
    press(Action::Confirm);
    require(screen() == home && app->online.game.id.empty(), "quitter la partie en ligne");
}

// Le jeu des souris, au plus court.
void catchMice(const std::string& name, bool captured) {
    Screen* const lesson = screen();
    const std::size_t expected = static_cast<std::size_t>(solveHunt(lesson->record()->last()).value().moves);
    std::size_t caught = 0;
    for (; miceLeft(lesson->record()->last()) > 0; ++caught) {
        require(caught < 20, "souris introuvables : " + name);
        const chess::Move move = solveHunt(lesson->record()->last()).value().first;
        const auto at = [](int square) { touch(square % 8 * 90 + 45, (7 - square / 8) * 90 + 45); };
        at(move.from);
        at(move.to);
        if (move.promotion != chess::PieceType::Empty) press(Action::Confirm);
        for (int k = 0; k < 60 && lesson->record()->size() > 0; ++k) wait(20);
        wait(20);
        if (captured && caught == 0) shot("52-souris-" + name);
    }
    require(caught == expected, "souris attrapées au plus court : " + name);
}

// Joue la leçon affichée, exercices compris.
void playCourse(const Course& course, bool captured) {
    Screen* const lesson = screen();
    for (std::size_t i = 0; i < course.steps.size(); ++i) {
        const CourseStep& step = course.steps[i];
        wait(20);
        inspect(std::string(course.key) + "-" + std::to_string(i + 1));
        if (captured || step.arrows[0] != 0) shot("51-lecon-" + std::string(course.key) + "-" + std::to_string(i + 1));
        if (step.hunt != nullptr && step.success != nullptr) catchMice(std::string(course.key) + "-" + std::to_string(i + 1), captured);
        std::istringstream line(step.solution == nullptr ? "" : step.solution);
        std::size_t played = 0;
        for (std::string token; line >> token; ++played) {
            const GameRecord& record = *lesson->record();
            if (played % 2 == 1) {
                for (int k = 0; k < 60 && record.size() == played; ++k) wait(50);
                require(record.size() == played + 1, "la réponse est jouée");
                continue;
            }
            const chess::Move move = *chess::parseSan(record.last(), token.substr(0, token.find('|')));
            // Jouer au doigt, plateau retourné ou non.
            const bool flipped = record.at(0).sideToMove == chess::Color::Black;
            const auto tap = [&](int square) {
                const int file = flipped ? 7 - square % 8 : square % 8, rank = flipped ? square / 8 : 7 - square / 8;
                touch(file * 90 + 45, rank * 90 + 45);
            };
            for (int k = 0; k < 40 && record.size() == played; ++k) {
                wait(60);
                tap(move.from);
                tap(move.to);
                if (move.promotion != chess::PieceType::Empty) {
                    const int choice = move.promotion == chess::PieceType::Queen ? 0 : 3;
                    for (int c = 0; c < choice; ++c) press(Action::Right);
                    press(Action::Confirm);
                }
            }
            require(record.size() == played + 1, std::string("exercice ") + course.key + " " + std::to_string(i + 1));
        }
        inspect(std::string(course.key) + "-" + std::to_string(i + 1) + "-fin");
        if (captured && played > 0) shot("52-reussi-" + std::string(course.key) + "-" + std::to_string(i + 1));
        press(Action::Confirm);
    }
}

void testCourses() {
    Screen* const home = screen();
    openEntry(Courses);
    Screen* const menu = screen();
    require(menu != home, "la tuile ouvre les leçons");
    shot("50-lecons");
    int index = 0;
    for (const CourseGroup& group : courseGroups()) {
        for (const Course& course : group.courses) {
            app->push(makeCourseScreen(course));
            app->frame({});
            playCourse(course, index % 5 == 1);
            require(app->settings.coursesDone.count(course.key) == 1, std::string("leçon terminée : ") + course.key);
            if (app->dialogOpen()) {
                press(Action::Right);
                press(Action::Confirm);
            }
            require(screen() == menu, "retour au sommaire");
            ++index;
        }
    }
    shot("53-lecons-faites");
    // Mauvais coup, puis indice.
    app->push(makeCourseScreen(*courseNamed("fourchette")));
    app->frame({});
    tapMove("d5b4");
    require(screen()->record()->size() == 0, "un mauvais coup est refusé");
    press(Action::X);
    press(Action::X);
    shot("54-lecon-indice");
    back();
    back();
    require(screen() == home, "retour à l'accueil");
}

void testTraining() {
    forgetGames();
    Screen* const home = screen();
    app->settings.bot = "malo";
    openEntry(Practise);
    Screen* const setup = screen();
    require(setup != home, "la tuile ouvre l'entraînement");
    shot("41-entrainement");
    app->settings.trainAids[AidWarning] = false;  // testWarning s'en charge ; ici, chaque coup part aussitôt
    const std::string drawn = app->settings.bot;
    press(Action::Y);
    require(app->settings.bot != drawn, "bot au hasard");
    app->settings.bot = "malo";
    // Couleur au hasard : les deux doivent sortir.
    tap(2);
    require(app->settings.trainSide == 3, "couleur au hasard");
    bool seen[2] = {false, false};
    for (int i = 0; i < 40; ++i) {
        GameSetup draw;
        chooseSide(*app, draw, 3);
        seen[static_cast<int>(draw.human)] = draw.randomSide;
    }
    require(seen[0] && seen[1], "les deux couleurs sortent");
    tap(0);
    const bool best = app->settings.trainAids[AidBest];
    tap(20 + AidBest);
    if (best) tap(20 + AidBest);
    require(app->settings.trainAids[AidBest], "activer les meilleurs coups");
    press(Action::R);
    require(app->settings.bot == "mina", "bot suivant");
    press(Action::L);
    press(Action::Plus);
    const GameRecord* game = screen()->record();
    require(game != nullptr, "la partie commence");
    wait(4000);
    shot("42-entrainement-debut");
    dragMove("e2e4");
    require(game->size() == 1, "coup du joueur");
    // Deux pré-coups pendant que le bot réfléchit.
    dragMove("g1f3");
    dragMove("b1c3");
    require(game->size() == 1, "un pré-coup attend");
    app->gfx.screenshot(captures + "/43-pre-coups.png");
    for (int i = 0; i < 100 && game->size() < 5; ++i) wait(100);
    require(game->size() >= 5 && game->moves()[2] == chess::Move{6, 21} && game->moves()[4] == chess::Move{1, 18}, "les pré-coups sont joués dans l'ordre");
    // B annule un pré-coup sans quitter la partie.
    for (int i = 0; i < 100 && game->size() < 6; ++i) wait(100);
    Screen* const playing = screen();
    std::string line;
    for (const std::string& san : game->sans()) line += san + " ";
    dragMove("a2a3");
    const std::size_t played = game->size();
    dragMove("h2h3");
    const std::size_t then = game->size();
    press(Action::Back);
    require(screen() == playing && !app->dialogOpen(), "B annule le pré-coup, après " + line + std::to_string(played) + " " + std::to_string(then));
    for (int i = 0; i < 100 && game->size() < 8; ++i) wait(100);
    wait(300);
    require(game->size() == 8, "le pré-coup annulé n'est pas joué");
    wait(5000);
    shot("44-entrainement-bilan");
    press(Action::X);
    require(game->size() == 6, "reprendre son coup");
    // Aides à la manette : - puis A coupe le bilan en direct.
    press(Action::Minus);
    press(Action::Confirm);
    require(!app->settings.trainAids[AidReview], "couper le bilan à la manette");
    press(Action::Confirm);
    press(Action::Back);
    require(screen() == playing && !app->dialogOpen(), "B referme les aides");
    press(Action::Back);
    press(Action::Right);
    press(Action::Confirm);
    require(screen() == setup, "retour à la préparation");

    forgetGames();
    // Avec les Noirs : le bot commence.
    tap(1);
    press(Action::Plus);
    game = screen()->record();
    for (int i = 0; i < 100 && game->size() < 1; ++i) wait(100);
    require(game->size() == 1, "le bot ouvre la partie");
    wait(2500);
    shot("45-entrainement-noirs");
    press(Action::Back);
    if (app->dialogOpen()) {
        press(Action::Right);
        press(Action::Confirm);
    }

    forgetGames();
    // Les deux camps : une menace de mat, la gaffe, puis la fin.
    tap(3);
    shot("46-entrainement-deux");
    press(Action::Plus);
    game = screen()->record();
    for (const char* move : {"e2e4", "e7e5", "f1c4", "b8c6", "d1h5"}) tapMove(move);
    require(game->size() == 5, "les deux camps");
    press(Action::X);
    require(game->size() == 4, "les deux camps : X annule un coup");
    tapMove("d1h5");
    wait(6000);
    shot("47-menace");
    tapMove("g8f6");
    wait(6000);
    shot("48-gaffe-en-direct");
    tapMove("h5f7");
    wait(4000);
    shot("49-entrainement-fin");
    Screen* const ended = screen();
    press(Action::X);
    require(screen() != ended, "le bilan complet s'ouvre");
    waitReview();
    back();
    back();
    back();
    require(screen() == home, "retour à l'accueil");
}

// Les écrans principaux dans les thèmes clair et OLED.
void testThemes() {
    ReviewSetup review;
    for (const chess::Move& move : chess::parsePgn("e4 e5 Bc4 Nc6 Qh5 Nf6 Qxf7#").moves) review.record.play(move);
    review.white.name = "Alice";
    review.black.name = "Bruno";
    review.outcome = "Échec et mat, les Blancs gagnent";
    for (const char* theme : {"clair", "oled"}) {
        app->settings.theme = theme;
        app->applyTheme();
        app->applySkin();
        const std::string prefix = std::string("40-") + theme + "-";
        shot(prefix + "accueil");
        const auto page = [&](std::unique_ptr<Screen> opened, const char* name) {
            app->push(std::move(opened));
            shot(prefix + name);
            app->pop();
            app->frame({});
        };
        page(makeBotsScreen(), "bots");
        app->settings.bot = "tal@1600";
        page(makeBotsScreen(), "grands-joueurs");
        app->settings.bot = "nora";
        page(makeTrainingScreen(), "entrainement");
        app->settings.pathStars = "3321";
        page(makePathScreen(), "parcours");
        app->settings.pathStars.clear();
        page(makePuzzlesScreen(), "problemes");
        page(makeCoursesScreen(), "lecons");
        page(makeOpeningsScreen(), "ouvertures");
        page(makeAppearanceScreen(), "apparence");
        app->push(makeGuideScreen(openingLessons().front()));
        app->frame({});
        for (int i = 0; i < 12; ++i) press(Action::R);
        shot(prefix + "lecon");
        press(Action::Back);
        app->push(makeReviewScreen(review));
        wait(100);
        waitReview();
        shot(prefix + "bilan");
        press(Action::Confirm);
        for (int i = 0; i < 6; ++i) press(Action::R);
        shot(prefix + "bilan-coup");
        press(Action::Back);
        press(Action::Back);
    }
    const Theme& oled = app->theme();
    require(oled.back.r + oled.back.g + oled.back.b == 0, "le fond OLED est noir");
    // Chaque robe se reconnaît en pleine partie, et ses pièces noires se détachent de son plateau.
    const auto apart = [](SDL_Color x, SDL_Color y) { return std::abs(x.r - y.r) + std::abs(x.g - y.g) + std::abs(x.b - y.b); };
    for (const Theme& one : themes()) {
        require(apart(one.deep, one.dark) > 220 && apart(one.last, one.dark) > 60 && apart(one.last, one.light) > 60, std::string("plateau lisible, ") + one.key);
        require(apart(one.stage, one.back) > 30 && apart(one.accent, one.card) > 60 && apart(one.accent, one.cat) > 60, std::string("scène et choix visibles, ") + one.key);
        for (const Theme& two : themes()) require(&one == &two || apart(one.dark, two.dark) + apart(one.stage, two.stage) + apart(one.deep, two.deep) > 100, std::string("robes distinctes, ") + one.key + " " + two.key);
    }
    for (const Theme& coat : themes()) {
        app->settings.theme = coat.key;
        app->applyTheme();
        app->applySkin();
        const auto page = [&](std::unique_ptr<Screen> opened, const char* name) {
            app->push(std::move(opened));
            shot(std::string("41-") + coat.key + "-" + name);
            app->pop();
            app->frame({});
        };
        page(makeAppearanceScreen(), "apparence");
        page(makeTrainingScreen(), "entrainement");
        page(makePaceScreen(app->settings.botPace), "type");
        page(makeHotseatScreen(), "a-deux");
    }
}

// Une image de chaque écran, sans rien jouer : pour comparer avec les maquettes.
void fillHistory();
void addMistake();
void testScreens() {
    fillHistory();
    addMistake();
    app->settings.pathStars = "3323231";
    app->settings.coursesDone = {"fourchette", "clouage"};
    app->settings.rushBest = {14, 22, 31};
    app->settings.puzzleRating = 1000;
    const auto open = [](std::unique_ptr<Screen> opened, const std::string& name) {
        app->push(std::move(opened));
        shot(name);
    };
    const auto close = [] {
        app->pop();
        app->frame({});
    };
    shot("a01-accueil");
    // Toucher le chat : il réagit de six façons, et reste au menu ; sans animations, il ne fait que parler.
    Screen* const home = screen();
    const bool still = app->motion.still;
    for (const bool moving : {false, true}) {
        app->motion.still = !moving;
        wait(100);
        std::set<std::string> reactions;
        for (int i = 0; i < 6; ++i) {
            tap(210);
            require(screen() == home, "toucher le chat n'ouvre rien");
            reactions.insert(app->audio.heard.back());
            const std::size_t heard = app->audio.heard.size();
            tap(210);
            require(app->audio.heard.size() == heard, "un second appui aussitôt ne le coupe pas");
            if (moving && app->audio.heard.back() == "bond") {  // il disparaît tout entier : ni tête, ni bouche, ni mot
                bool gone = false;
                for (const Uint32 end = SDL_GetTicks() + 1500; !gone && static_cast<Sint32>(end - SDL_GetTicks()) > 0;) {
                    wait(20);
                    gone = shows(app->theme().back, {{432, 60}, {432, 300}, {432, 440}, {432, 560}, {200, 500}, {664, 500}});
                }
                require(gone, "le chat disparaît avec sa bouche");
            }
            wait(250);
            inspect("chat touché " + std::to_string(i));
            if (moving) shot("a01-chat-" + std::to_string(i + 1));
            wait(300);
        }
        require(reactions.size() == (moving ? 6 : 3), "réactions différentes : " + std::to_string(reactions.size()));
    }
    app->motion.still = still;
    wait(1500);
    open(makeBotsScreen(), "a02-bots");
    press(Action::R);
    shot("a03-joueurs");
    close();
    app->settings.bot = "nora";
    open(makeHotseatScreen(), "a04-a-deux");
    close();
    open(makePaceScreen(app->settings.botPace), "a05-type");
    close();
    open(makeTrainingScreen(), "a06-entrainement");
    close();
    open(makePuzzlesScreen(), "a07-problemes");
    press(Action::R);
    shot("a08-mats");
    press(Action::L);
    press(Action::L);
    shot("a08-en-ligne");
    close();
    open(makePathScreen(), "a09-parcours");
    close();
    open(makeLevelScreen(2), "a10-niveau");
    press(Action::X);
    shot("a10-indice");
    close();
    open(makeRushScreen(), "a11-chrono");
    press(Action::Confirm);
    wait(500);
    shot("a12-chrono-partie");
    close();
    close();
    open(makeCoursesScreen(), "a13-lecons");
    press(Action::Minus);
    shot("a13-trier");
    back();
    close();
    open(makeCourseScreen(*courseNamed("fourchette")), "a14-lecon");
    close();
    open(makeOpeningsScreen(), "a15-ouvertures");
    press(Action::Confirm);
    shot("a16-variantes");
    back();
    press(Action::R);
    shot("a15-noires");
    press(Action::R);
    shot("a15-joueurs");
    close();
    open(makeGuideScreen(openingLessons().front()), "a17-visite");
    for (int i = 0; i < 5; ++i) press(Action::R);
    shot("a17-visite-coup");
    press(Action::Confirm);
    shot("a17-et-lui");
    press(Action::Confirm);
    for (int i = 0; i < 12; ++i) press(Action::R);
    shot("a17-visite-fin");
    close();
    open(makeExplorerScreen(nullptr), "a18-explorateur");
    close();
    open(makeLessonScreen(openingLessons().front()), "a19-memoire");
    close();
    open(makeStudiesScreen(), "a20-lichess");
    close();
    open(makeFamousGamesScreen(), "a21-celebres");
    press(Action::Confirm);
    shot("a21-choix");
    press(Action::Confirm);
    for (int i = 0; i < 25; ++i) press(Action::R);
    shot("a22-celebre");
    close();
    close();
    open(makeProfileScreen(), "a23-profil");
    close();
    open(makeHistoryScreen(), "a24-parties");
    close();
    open(makeMistakesScreen(), "a25-erreurs");
    press(Action::Plus);
    shot("a26-erreur");
    close();
    close();
    open(makeLichessScreen(), "a27-en-ligne");
    close();
    open(makeChessComScreen(), "a28-chesscom");
    close();
    open(makeSettingsScreen(), "a29-reglages");
    press(Action::R);
    shot("a30-apparence");
    close();
    open(makeSettingsScreen(), "a31-reglages");
    press(Action::Confirm);
    shot("a31-langues");
    close();
    close();
    open(makeUpdateScreen(), "a32-maj");
    close();
    GameSetup setup;
    setup.opponent = "nora";
    open(makeGameScreen(setup), "a33-partie");
    tapMove("e2e4");
    shot("a33-partie-coup");
    press(Action::Plus);
    shot("a34-quitter");
    back();
    close();
    ReviewSetup review;
    for (const chess::Move& move : chess::parsePgn("e4 e5 Bc4 Nc6 Qh5 Nf6 Qxf7#").moves) review.record.play(move);
    review.white.name = "Alice";
    review.black.name = "Bruno";
    review.outcome = "Échec et mat, les Blancs gagnent";
    open(makeReviewScreen(review), "a35-analyse");
    waitReview();
    shot("a36-bilan");
    press(Action::Confirm);
    for (int i = 0; i < 6; ++i) press(Action::R);
    wait(300);
    shot("a37-revoir");
    close();
}

// Chaque langue sur les écrans principaux : rien ne manque, rien ne déborde.
// Une langue demandée seule passe aussi par toutes les leçons et par un bilan (plus long).
// Des parties finies : la première contient de vraies fautes des Noirs.
void fillHistory() {
    const std::tuple<const char*, const char*, chess::Color, chess::Result, double> played[] = {
        {"nora", "e4 e5 Nf3 d6 d4 Bg4 dxe5 Bxf3 Qxf3 dxe5 Bc4 Nf6 Qb3 Qe7 Nc3 c6 Bg5 b5 Nxb5 cxb5 Bxb5+ Nbd7 O-O-O Rd8 Rxd7 Rxd7 Rd1 Qe6 Bxd7+ Nxd7 Qb8+ Nxb8 Rd8#", chess::Color::Black, chess::Result::WhiteWins, -1},
        {"malo", "e4 e5 Nf3 Nc6 Bc4 Bc5 c3 Nf6 d3 d6", chess::Color::White, chess::Result::WhiteWins, 61},
        {"malo", "e4 c5 Nf3 d6 d4 cxd4 Nxd4 Nf6 Nc3 a6", chess::Color::White, chess::Result::Draw, 68},
        {"nora", "d4 d5 c4 e6 Nc3 Nf6 Bg5 Be7", chess::Color::Black, chess::Result::BlackWins, 74},
        {"morphy@1600", "e4 e6 d4 d5 Nc3 Nf6 Bg5 Be7", chess::Color::White, chess::Result::BlackWins, 72},
        {"malo", "e4 e5 Nf3 Nc6 Bb5 a6 Ba4 Nf6", chess::Color::White, chess::Result::WhiteWins, 83},
    };
    int day = 1;
    for (const auto& [bot, line, human, result, accuracy] : played) {
        FinishedGame game;
        game.opponent = bot;
        game.human = human;
        game.result = result;
        game.reason = result == chess::Result::Draw ? chess::EndReason::Repetition : chess::EndReason::Resignation;
        game.date = "2026-12-0" + std::to_string(day++);
        game.seconds = day % 2 == 0 ? 300 : 0;
        game.increment = day % 4 == 0 ? 3 : 0;
        game.start = chess::toFen(chess::initialPosition());
        GameRecord record;
        const Opening* opening = nullptr;
        for (const chess::Move& move : chess::parsePgn(line).moves) {
            record.play(move);
            if (const Opening* found = app->openings.find(record.last())) opening = found;
            game.moves += (game.moves.empty() ? "" : " ") + chess::toUci(move);
        }
        if (opening != nullptr) {
            game.eco = opening->eco;
            game.opening = opening->name;
        }
        const int id = app->history.add(game);
        if (accuracy >= 0) app->history.reviewed(id, accuracy, accuracy);
    }
}

// Une gaffe connue, sans attendre l'analyse.
void addMistake() {
    const FinishedGame& game = app->history.games().front();
    const GameRecord record = recordOf(game);
    Verdict verdict;
    verdict.moves.resize(record.size());
    verdict.moves[17].quality = Quality::Blunder;  // 9... b5
    verdict.moves[17].loss = 30;
    verdict.moves[17].best = chess::parseUci("e7c7");
    app->revisions.collect(record, verdict, game.human, opponentName(game), game.date);
}

// Profil, parties, erreurs, chrono et parties célèbres, dans la langue en cours.
void testProgressTexts(const std::string& prefix, bool brief) {
    // La langue précédente a déjà résolu l'erreur : elle doit être à revoir aujourd'hui.
    while (!app->revisions.mistakes().empty()) app->revisions.forget(std::string(app->revisions.mistakes().front().position));
    addMistake();
    const auto open = [&](std::unique_ptr<Screen> opened, const std::string& name) {
        app->push(std::move(opened));
        wait(30);
        shot(prefix + name);
    };
    const auto close = [&] {
        app->pop();
        app->frame({});
    };
    open(makeProfileScreen(), "profil");
    close();
    open(makeHistoryScreen(), "parties");
    press(Action::Confirm);
    inspect("actions sur une partie");
    press(Action::Up);
    press(Action::Confirm);
    inspect("supprimer une partie");
    back();
    close();
    open(makeMistakesScreen(), "erreurs");
    press(Action::X);
    inspect("oublier une erreur");
    back();
    press(Action::Plus);
    shot(prefix + "erreur");
    press(Action::X);
    inspect("erreur, indice");
    press(Action::Y);
    shot(prefix + "erreur-solution");
    close();
    close();
    open(makeRushScreen(), "chrono");
    press(Action::Confirm);
    wait(400);
    shot(prefix + "chrono-partie");
    back();
    inspect("arrêter la série");
    press(Action::Right);
    press(Action::Confirm);
    require(app->middleOf(700).has_value(), "la série est arrêtée");
    shot(prefix + "chrono-fin");
    close();
    close();
    open(makeFamousGamesScreen(), "celebres");
    close();
    for (const FamousGame& game : famousGames()) {
        openFamousGame(*app, game);
        inspect(std::string("partie célèbre ") + game.player);
        press(Action::Confirm);
        wait(20);
        for (const FamousGame::Note& note : game.notes) {
            while (screen()->record()->view() < static_cast<std::size_t>(note.ply)) app->top()->update(*app, [] { Input next; next.action = Action::R; return next; }());
            inspect(std::string("partie célèbre ") + game.player + " " + std::to_string(note.ply));
        }
        if (&game == &famousGames().front()) shot(prefix + "celebre");
        close();
        if (brief) break;
    }
    openFamousGame(*app, famousGames().front());
    press(Action::Right);
    press(Action::Confirm);
    wait(30);
    inspect("partie célèbre à deviner");
    close();
    app->push(makeLessonScreen(openingLessons()[0], true));
    wait(20);
    shot(prefix + "revision");
    close();
    if (brief) return;
    shot(prefix + "accueil");
    open(makePuzzlesScreen(), "problemes");
    close();
    open(makeOpeningsScreen(), "ouvertures");
    press(Action::R);
    press(Action::R);
    press(Action::Confirm);
    inspect("grand joueur et sa partie");
    back();
    close();
    open(makeCoursesScreen(), "lecons");
    close();
}

// La fiche des 18 bots et des 16 grands joueurs, dans toutes les langues.
void testOpponents() {
    std::vector<std::string> keys;
    for (const auto& bot : bots()) keys.push_back(bot.key);
    // Les forces les plus larges à l'écran : elles laissent le moins de place au texte.
    for (const auto& player : famousPlayers()) for (const int level : {2000, 2600}) keys.push_back(playerKey(player.key, level));
    require(keys.size() == 18 + 2 * 16, "18 bots et 16 grands joueurs");
    for (const Language& item : languages()) {
        const std::string code = item.code;
        const bool system = code == "ru" || code == "ja" || code == "ko" || code.rfind("zh", 0) == 0;
        if (system && std::getenv("PAWS_POLICE") == nullptr) continue;
        app->settings.language = code;
        app->applyLanguage();
        for (const std::string& key : keys) {
            app->settings.bot = key;
            app->push(makeBotsScreen());
            wait(60);
            require(app->settings.bot == key, "fiche de " + key);
            inspect("fiche de " + key);
            app->pop();
            app->frame({});
        }
        std::cout << code << " : " << keys.size() << " fiches\n" << std::flush;
    }
    app->settings.language = "fr";
    app->applyLanguage();
}

// La page de bienvenue, telle qu'on la voit dans la langue en cours.
void tutorialSteps(const std::string& prefix) {
    app->push(makeTutorialScreen(true));
    app->frame({});
    shot(prefix + "bienvenue");
    tap(2);
}

void testLanguages(const std::string& only) {
    fillHistory();
    app->revisions.opening(openingLessons()[0].name, false, today() - 1);
    ReviewSetup review;
    for (const chess::Move& move : chess::parsePgn("e4 e5 Bc4 Nc6 Qh5 Nf6 Qxf7#").moves) review.record.play(move);
    review.white.name = "Alice";
    review.black.name = "Bruno";
    review.outcome = "Échec et mat, les Blancs gagnent";
    for (const Language& item : languages()) {
        const std::string code = item.code;
        if (!only.empty() && only != code) continue;
        const bool system = code == "ru" || code == "ja" || code == "ko" || code.rfind("zh", 0) == 0;
        app->settings.language = code;
        app->applyLanguage();
        require(language().code == code, "langue " + code);
        require(code == "fr" || tr("Réglages") != "Réglages", "traduction chargée : " + code);
        // Hors console, ces écritures demandent une police fournie par PAWS_POLICE.
        if (system && std::getenv("PAWS_POLICE") == nullptr) continue;
        const std::string prefix = "70-" + code + "-";
        const auto open = [&](std::unique_ptr<Screen> opened, const std::string& name) {
            app->push(std::move(opened));
            wait(30);
            shot(prefix + name);
        };
        const auto close = [&] {
            app->pop();
            app->frame({});
        };
        shot(prefix + "accueil");
        app->settings.bot = "carlsen@2000";
        open(makeBotsScreen(), "grands-joueurs");
        close();
        for (const char* key : {"anand@1200", "caruana@1200", "fischer@1200"}) {
            app->settings.bot = key;
            shot(prefix + "accueil-" + std::string(key).substr(0, 5));
            open(makeTrainingScreen(), "entrainement-joueur");
            close();
        }
        app->settings.bot = "malo";
        open(makeBotsScreen(), "bots");
        close();
        open(makeHotseatScreen(), "a-deux");
        close();
        for (const int mode : {Pace::Classic, Pace::Chess960, Pace::Blitz}) {
            app->settings.botPace = {mode, 5, 3};  // les textes les plus longs
            open(makePaceScreen(app->settings.botPace), "type-" + std::to_string(mode));
            close();
        }
        app->settings.hotseatPace = app->settings.botPace;
        open(makeBotsScreen(), "bots-blitz");
        close();
        open(makeHotseatScreen(), "a-deux-blitz");
        close();
        inspect("accueil en blitz");
        GameSetup quit;
        quit.bot = false;
        app->push(makeGameScreen(quit));
        wait(250);
        tapMove("e2e4");
        inspect("partie à deux");
        press(Action::Plus);
        inspect("quitter ou abandonner");
        press(Action::Left);
        press(Action::Confirm);
        inspect("abandon");
        press(Action::Right);
        press(Action::Confirm);
        wait(50);
        inspect("partie abandonnée");
        close();
        for (int mode = 0; mode < 3; ++mode) {
            GameSetup left;
            left.bot = mode != 0;
            left.training = mode == 2;
            left.opponent = "capablanca";
            app->push(makeGameScreen(left));
            wait(250);
            tapMove("e2e4");
            press(Action::Plus);
            press(Action::Down);
            press(Action::Confirm);
        }
        for (const auto slot : {SavedGames::Training, SavedGames::Bot}) {
            inspect("accueil avec parties en attente " + std::to_string(slot));
            app->saved.keep(*app->saved.at(slot));
        }
        inspect("accueil, entraînement à deux camps");
        openEntry(BotGame);
        inspect("reprendre contre un bot");
        back();
        openEntry(TwoPlayers);
        inspect("reprendre à deux");
        back();
        forgetGames();
        app->settings.botPace = app->settings.hotseatPace = {};
        open(makeTrainingScreen(), "entrainement");
        close();
        app->settings.pathStars = "3321";
        open(makePathScreen(), "parcours");
        close();
        open(makeLevelScreen(2), "niveau");
        press(Action::X);
        wait(30);
        inspect("niveau, indice");
        close();
        app->settings.pathStars.clear();
        open(makePuzzlesScreen(), "problemes");
        close();
        open(makeCoursesScreen(), "lecons");
        close();
        open(makeStudiesScreen(), "exercices");
        close();
        open(makeOpeningsScreen(), "ouvertures");
        press(Action::Minus);
        inspect("trier les ouvertures");
        back();
        for (int tab = 0; tab < 2; ++tab) {
            for (int i = 0; i < (only.empty() ? 1 : 16); ++i) {
                inspect("ouverture " + std::to_string(tab) + "-" + std::to_string(i));
                press(Action::Confirm);
                inspect("variantes " + std::to_string(tab) + "-" + std::to_string(i));
                back();
                press(Action::Down);
            }
            press(Action::R);
        }
        shot(prefix + "ouvertures-joueurs");
        for (int i = 0; i < (only.empty() ? 1 : 16); ++i) {
            tap(500 + i);
            require(app->dialogOpen(), "choix de la leçon");
            inspect("choix d'un joueur " + std::to_string(i));
            back();
        }
        close();
        for (const Lesson& lesson : openingLessons()) {
            if (only.empty() && &lesson != &openingLessons().front()) break;
            app->push(makeGuideScreen(lesson));
            for (std::size_t i = 0, last = 0; i < 24; ++i) {
                inspect(std::string("visite ") + lesson.name + " " + std::to_string(i));
                Input next;
                next.action = Action::R;
                app->frame(next);
                const std::size_t ply = screen()->record() != nullptr ? screen()->record()->size() : i + 1;
                if (ply == last && i > 1) break;
                last = ply;
            }
            if (&lesson == &openingLessons().front()) shot(prefix + "visite");
            close();
        }
        for (const Lesson& lesson : openingLessons()) {
            app->push(makeLessonScreen(lesson));
            wait(20);
            inspect(std::string("leçon d'ouverture ") + lesson.name);
            if (&lesson == &openingLessons().front()) shot(prefix + "a-jouer");
            close();
        }
        open(makeExplorerScreen(nullptr), "explorateur");
        close();
        for (const auto& group : courseGroups()) {
            for (const Course& course : group.courses) {
                if (only.empty()) break;
                app->push(makeCourseScreen(course));
                wait(20);
                inspect(std::string("leçon ") + course.key);
                close();
            }
        }
        if (only.empty()) testProgressTexts(prefix, true);
        open(makeChessComScreen(), "chesscom");
        close();
        open(makeLichessScreen(), "lichess");
        close();
        open(makeSettingsScreen(), "reglages");
        press(Action::Confirm);
        shot(prefix + "langues");
        close();
        close();
        open(makeCreditsScreen(), "credits");
        close();
        open(makeUpdateScreen(), "maj");
        updateStates(prefix + "maj-");
        close();
        open(makeAppearanceScreen(), "apparence");
        close();
        if (only.empty()) continue;
        app->push(makeReviewScreen(review));
        wait(100);
        waitReview();
        shot(prefix + "bilan");
        press(Action::Confirm);
        for (int i = 0; i < 7; ++i) {
            wait(30);
            inspect("bilan, coup " + std::to_string(i));
            press(Action::R);
        }
        shot(prefix + "bilan-coup");
        back();
        back();
        press(Action::Plus);
        shot(prefix + "quitter");
        back();
    }
    app->settings.language = "fr";
    app->applyLanguage();
}

void testMistakes() {
    Screen* const list = screen();
    for (int i = 0; i < 900 && app->revisions.mistakes().empty(); ++i) wait(100);
    require(!app->revisions.mistakes().empty() && app->history.games().front().reviewed(), "la partie en attente est analysée toute seule");
    wait(100);
    shot("83-erreurs");
    const std::size_t due = app->revisions.dueMistakes(today()).size();
    press(Action::Plus);
    require(screen() != list, "la révision commence");
    shot("84-erreur");
    const auto position = [] { return chess::toFen(screen()->record()->at(0)); };
    const auto play = [](const std::string& uci) {
        const bool flipped = screen()->record()->at(0).sideToMove == chess::Color::Black;
        const auto at = [&](const std::string& square) {
            const int x = squareX(square), y = squareY(square);
            touch(flipped ? 720 - x : x, flipped ? 720 - y : y);
        };
        at(uci.substr(0, 2));
        at(uci.substr(2, 2));
    };
    const Mistake first = *app->revisions.find(position());
    play(first.played);  // la même erreur est refusée sans calcul
    require(screen()->record()->size() == 0, "le coup de la partie est refusé");
    shot("85-erreur-refusee");
    wait(900);
    play(first.best);
    require(screen()->record()->size() == 1 && app->revisions.find(first.position)->card.due == today() + 1, "trouvé au second essai : à revoir demain");
    shot("86-erreur-trouvee");
    if (due > 1) {
        press(Action::Confirm);
        const Mistake second = *app->revisions.find(position());
        // Un autre coup légal, quelconque : Stockfish juge sans bloquer.
        for (const chess::Move& move : chess::legalMoves(screen()->record()->at(0))) {
            const std::string uci = chess::toUci(move);
            if (uci == second.best || uci == second.played || uci.size() > 4) continue;
            play(uci);
            break;
        }
        inspect("vérification d'un coup");
        for (int i = 0; i < 80 && screen()->record()->size() == 0; ++i) wait(50);
        wait(900);
        if (screen()->record()->size() == 0) press(Action::Y);
        require(screen()->record()->size() == 1, "solution montrée");
        shot("87-erreur-solution");
    }
    back();
    require(screen() == list, "retour aux erreurs");
}

void testRush() {
    app->push(makeRushScreen());
    shot("88-chrono");
    Screen* const modes = screen();
    press(Action::Confirm);
    Screen* const rush = screen();
    require(rush != modes, "la série commence");
    const auto ready = [] {
        for (int i = 0; i < 60; ++i) {
            wait(30);
            if (screen()->record() != nullptr && screen()->record()->size() % 2 == 1) return;
        }
    };
    const auto side = [&](const std::string& uci) {
        const bool flipped = screen()->record()->last().sideToMove == chess::Color::Black;
        const auto at = [&](const std::string& square) { touch(flipped ? 720 - squareX(square) : squareX(square), flipped ? 720 - squareY(square) : squareY(square)); };
        at(uci.substr(0, 2));
        at(uci.substr(2, 2));
    };
    // Les vraies solutions, retrouvées par la position de départ.
    std::map<std::string, Puzzle> solutions;
    for (std::size_t i = 0; i < app->puzzles.size(); ++i) {
        Puzzle puzzle;
        if (app->puzzles.read(i, puzzle) && puzzle.rating < 900) solutions[chess::toFen(puzzle.start)] = puzzle;
    }
    const auto solve = [&] {
        const auto found = solutions.find(chess::toFen(screen()->record()->at(0)));
        require(found != solutions.end(), "solution connue");
        const Puzzle& puzzle = found->second;
        for (int guard = 0; guard < 200; ++guard) {
            const GameRecord& record = *screen()->record();
            if (chess::toFen(record.at(0)) != found->first) return;  // problème suivant
            const std::size_t ply = record.size();
            if (ply < puzzle.moves.size() && (ply % 2 == 1) == puzzle.opponentFirst) {
                const std::string uci = chess::toUci(puzzle.moves[ply]);
                side(uci);
                if (uci.size() > 4) press(Action::Confirm);
            }
            wait(30);
        }
    };
    // Un coup légal qui n'est ni la solution, ni un mat, ni une promotion (elle ouvrirait un choix).
    const auto miss = [&] {
        const GameRecord& record = *screen()->record();
        const auto known = solutions.find(chess::toFen(record.at(0)));
        for (const chess::Move& move : chess::legalMoves(record.last())) {
            if (move.promotion != chess::PieceType::Empty) continue;
            if (known != solutions.end() && record.size() < known->second.moves.size() && known->second.moves[record.size()] == move) continue;
            chess::Position after = record.last();
            chess::Undo undo;
            chess::makeMove(after, move, undo);
            if (chess::legalMoves(after).empty()) continue;
            side(chess::toUci(move));
            return;
        }
    };
    const int rating = app->settings.puzzleRating;
    ready();
    for (int i = 0; i < 7; ++i) {
        solve();
        ready();
    }
    shot("89-chrono-partie");
    press(Action::Back);
    require(app->dialogOpen(), "arrêter demande confirmation");
    inspect("arrêter la série");
    press(Action::Confirm);
    for (int i = 0; i < 12 && !app->middleOf(700); ++i) {
        ready();
        if (!app->middleOf(700)) miss();
        wait(30);
        if (i == 0) inspect("problème raté");
        wait(1250);
    }
    require(app->middleOf(700).has_value(), "trois erreurs arrêtent la série");
    shot("90-chrono-fin");
    require(app->settings.rushBest[0] >= 5, "record gardé : " + std::to_string(app->settings.rushBest[0]));
    require(app->settings.puzzleRating == rating, "le niveau tactique ne bouge pas");
    press(Action::X);
    require(screen() != rush, "revoir les problèmes ratés");
    wait(1000);
    shot("91-chrono-rates");
    back();
    back();
    require(screen() == modes, "retour aux modes");
    back();
}

void testFamous() {
    app->push(makeFamousGamesScreen());
    shot("92-celebres");
    Screen* const list = screen();
    press(Action::Confirm);
    require(app->dialogOpen(), "choix du mode");
    shot("93-celebre-choix");
    press(Action::Confirm);
    require(screen() != list, "la partie s'ouvre");
    shot("94-celebre-histoire");
    for (int i = 0; i < 25; ++i) press(Action::R);
    shot("95-celebre-commentaire");
    while (!screen()->record()->atEnd()) press(Action::R);
    shot("96-celebre-fin");
    press(Action::Confirm);  // deviner
    wait(100);
    for (int i = 0; i < 400 && screen()->record()->size() < 6; ++i) wait(50);
    wait(250);
    shot("97-celebre-deviner");
    tapMove("h2h3");
    require(screen()->record()->size() == 6, "mauvais coup refusé");
    inspect("coup célèbre raté");
    wait(800);
    const std::vector<chess::Move> moves = chess::parsePgn(famousGameOf("morphy")->line).moves;
    for (int guard = 0; guard < 200 && screen()->record()->size() < moves.size(); ++guard) {
        const std::size_t ply = screen()->record()->size();
        if (ply % 2 == 0) {
            tapMove(chess::toUci(moves[ply]));
            if (screen()->record()->size() == ply) press(Action::Confirm);  // commentaire en pause
        } else {
            press(Action::Confirm);
            wait(700);
        }
    }
    require(screen()->record()->size() == moves.size(), "partie devinée jusqu'au bout");
    shot("98-celebre-score");
    const int score = app->settings.famousBest.at("morphy");
    require(score > 80 && score < 100, "un seul coup raté : " + std::to_string(score));
    back();
    require(screen() == list, "retour à la liste");
    shot("92-celebres-score");
    back();
}

void testProgress() {
    Screen* const home = screen();
    press(Action::Y);
    require(screen() != home, "Y ouvre le profil");
    shot("80-profil-vide");
    press(Action::X);
    shot("80-parties-vides");
    back();
    back();
    // Une vraie partie abandonnée entre dans l'historique.
    GameSetup setup;
    setup.opponent = "malo";
    app->push(makeGameScreen(setup));
    wait(250);
    tapMove("e2e4");
    for (int i = 0; i < 200 && screen()->record()->size() < 2; ++i) wait(50);
    press(Action::Plus);
    press(Action::Left);
    press(Action::Confirm);
    press(Action::Right);
    press(Action::Confirm);
    wait(100);
    require(app->history.games().size() == 1 && app->history.games()[0].points() == 0 && app->history.games()[0].opponent == "malo", "partie abandonnée rangée");
    app->pop();
    app->frame({});
    app->history.remove(app->history.games()[0].id);
    GameSetup two;
    two.bot = false;
    app->push(makeGameScreen(two));
    wait(250);
    for (const char* move : {"f2f3", "e7e5", "g2g4", "d8h4"}) tapMove(move);
    require(app->history.games().size() == 1 && app->history.games()[0].reason == chess::EndReason::Checkmate, "mat à deux rangé");
    app->pop();
    app->frame({});
    app->history.remove(app->history.games()[0].id);
    fillHistory();
    app->push(makeProfileScreen());
    shot("81-profil");
    press(Action::X);
    Screen* const games = screen();
    shot("82-parties");
    press(Action::R);
    inspect("parties contre un bot");
    press(Action::R);
    shot("82-parties-a-deux");
    press(Action::L);
    press(Action::L);
    press(Action::Confirm);
    require(app->dialogOpen(), "actions sur une partie");
    shot("82-partie-choix");
    press(Action::Confirm);
    require(screen() != games, "le bilan s'ouvre");
    wait(100);
    back();
    press(Action::X);
    inspect("export PGN");
    back();
    press(Action::Y);
    testMistakes();
    back();
    back();
    require(screen() == home, "retour à l'accueil");
    shot("99-accueil-a-revoir");
    testRush();
    testFamous();
    // Une leçon sue de mémoire revient à la révision.
    app->push(makeOpeningsScreen());
    wait(20);
    press(Action::Y);
    inspect("rien à réviser");
    app->revisions.opening(openingLessons()[0].name, false, today() - 1);
    app->revisions.opening(openingLessons()[1].name, true, today());
    wait(3200);  // le message précédent s'efface
    shot("99-ouvertures");
    app->push(makePuzzlesScreen());
    shot("99-problemes");
    app->pop();
    app->frame({});
    Screen* const openings = screen();
    press(Action::Y);
    require(screen() != openings, "la révision commence");
    wait(800);
    shot("99-revision");
    back();
    back();
    app->push(makeCoursesScreen());
    press(Action::Y);
    shot("99-lecons-celebres");
    back();
    back();
}

// A-t-on demandé ce son depuis le dernier appel à deafen() ?
bool heard(const std::string& name) {
    const std::vector<std::string>& all = app->audio.heard;
    return std::find(all.begin(), all.end(), name) != all.end();
}
void deafen() { app->audio.heard.clear(); }

// Joue une partie contre un bot depuis une position choisie : le joueur a les Blancs.
void against(const std::string& bot, const std::string& fen) {
    GameSetup setup;
    setup.opponent = bot;
    setup.start = chess::positionFromFen(fen);
    deafen();
    app->push(makeGameScreen(setup));
    app->frame({});
    app->frame({});
}

void testSounds() {
    // Chaque adversaire a ses quatre voix ; deux grands joueurs n'ont jamais la même.
    std::set<std::string> voices, borrowed;
    for (const BotProfile& bot : bots()) voices.insert(voiceOf(bot.key));
    for (const BotProfile& player : players()) borrowed.insert(voiceOf(player.key));
    require(voices.size() == 18 && borrowed.size() == 16, "une voix par adversaire");
    for (const std::string& voice : borrowed) require(voices.count(voice) == 1, "les grands joueurs empruntent la voix d'un bot");
    for (const std::string& voice : voices) {
        for (const char* mood : {"", "-surpris", "-ricane", "-decu"}) app->audio.play(voice + mood);
    }
    require(app->audio.unknown.empty(), "sons absents : " + (app->audio.unknown.empty() ? "" : *app->audio.unknown.begin()));

    // Des appuis en rafale ne s'empilent pas : un seul son de chaque sorte, le dernier demandé.
    if (app->audio.available()) {
        app->audio.stop("");
        SDL_Delay(300);
        const std::size_t before = app->audio.sounding();
        for (int i = 0; i < 6; ++i) {
            app->audio.play("robe", 1, 1, 160);
            SDL_Delay(60);
        }
        require(app->audio.sounding() <= before + 1, "six robes de suite ne font qu'un bruit");
        for (const char* voice : {"v-malo", "v-nora", "v-caissa"}) app->audio.play(voice, 1, 1, 100);
        require(app->audio.sounding() <= before + 2, "les voix ne se couvrent pas");
        app->audio.stop("");
        SDL_Delay(200);
    }

    // La valse joue dans les menus et se tait devant un échiquier.
    forgetGames();
    wait(1300);
    require(app->audio.musicOn(), "la valse joue à l'accueil");
    deafen();
    press(Action::Down);
    require(heard("cran") && heard("entree-2"), "chaque entrée du menu a son bruit");
    openEntry(BotGame);
    require(app->audio.musicOn(), "la valse joue au choix du bot");
    require(heard("valide") && heard(voiceOf(app->settings.bot)), "le bot choisi salue");
    deafen();
    tap(17);
    require(heard("v-caissa"), "le bot touché salue");
    press(Action::R);
    require(heard(voiceOf(app->settings.bot)) && isPlayerKey(app->settings.bot), "un grand joueur salue");
    press(Action::L);
    back();
    require(heard("retour"), "revenir s'entend");

    // Le joueur prend une dame pour rien : le bot s'étonne. Puis il est maté, et déçu.
    against("nora", "4k3/8/8/3q4/8/8/8/3QK2R w - - 0 1");
    require(heard("v-nora") && heard("depart"), "le bot salue au début de la partie");
    require(!app->audio.musicOn(), "la valse se tait pendant la partie");
    deafen();
    tapMove("d1d5");
    require(heard("leve") && heard("prise") && heard("v-nora-surpris"), "la prise d'une dame étonne le bot");
    forgetGames();
    press(Action::Plus);
    press(Action::Right);
    press(Action::Confirm);
    require(app->audio.musicOn(), "la valse reprend au menu");
    against("tal@1600", "6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1");
    require(heard("v-sacha"), "Tal salue avec la voix de Sacha");
    deafen();
    tapMove("a1a8");
    require(heard("tombe") && heard("victoire") && heard("v-sacha-decu") && !heard("echec"), "un mat contre un bot");
    back();
    // Abandonner : le bot ricane.
    against("viktor", "4k3/8/8/8/8/8/P7/4K3 w - - 0 1");
    tapMove("a2a4");
    wait(50);
    deafen();
    press(Action::Minus);
    press(Action::Right);
    press(Action::Confirm);
    require(heard("defaite") && heard("v-viktor-ricane"), "une défaite contre un bot");
    back();
    forgetGames();

    // À deux : roque, échec, promotion, et les bruits des pièces classiques.
    GameSetup two;
    two.bot = false;
    two.start = chess::positionFromFen("3k4/P7/8/8/8/8/8/4K2R w K - 0 1");
    app->push(makeGameScreen(two));
    wait(20);
    deafen();
    tapMove("e1g1");
    require(heard("roque"), "le roque");
    tapMove("d8c7");
    tapMove("a7a8");
    require(heard("choix") && !heard("couronne"), "le choix de la promotion");
    press(Action::Right);
    press(Action::Confirm);
    require(heard("creneaux") && !heard("pose1"), "une promotion en tour");
    deafen();
    press(Action::X);
    require(heard("annule"), "annuler un coup");
    app->settings.pieces = "classique";
    app->applySkin();
    forgetGames();
    press(Action::Plus);
    press(Action::Right);
    press(Action::Confirm);
    two.start = chess::positionFromFen("4k3/8/8/3p4/4P3/8/8/4K2R w - - 0 1");
    app->push(makeGameScreen(two));
    wait(20);
    deafen();
    tapMove("e4d5");
    tapMove("e8d7");
    tapMove("h1h7");
    require(heard("mange") && heard("menace") && !heard("prise") && !heard("echec"), "les pièces classiques ne griffent pas");
    forgetGames();
    press(Action::Plus);
    press(Action::Right);
    press(Action::Confirm);
    app->settings.pieces = "chats";
    app->applySkin();

    // Un problème : la mauvaise réponse, l'indice.
    app->push(makeLevelScreen(0));
    app->frame({});
    wait(900);
    deafen();
    press(Action::X);
    require(heard("indice"), "un indice s'entend");
    press(Action::Y);
    press(Action::Back);
    if (app->dialogOpen()) {
        press(Action::Right);
        press(Action::Confirm);
    }
}

// --- Ce qui aide à progresser

// Ouvre un écran et attend qu'il soit en place.
void enter(std::unique_ptr<Screen> opened) {
    app->push(std::move(opened));
    app->frame({});
    app->frame({});
}

// Un coup fautif du joueur au trait, dont la réponse prend quelque chose.
std::optional<chess::Move> blunderIn(const GameRecord& record, const chess::Move& avoid, double least = 0) {
    const chess::Position position = record.last();
    const std::string words = tr("Laisse {0} en prise en {1}."), start = words.substr(0, words.find('{'));
    for (const chess::Move& move : chess::legalMoves(position)) {
        if (move == avoid || move.promotion != chess::PieceType::Empty) continue;
        MoveCheck check;
        check.ask(position, move, least > 0);
        for (;;) {
            if (const auto why = check.take()) {
                if (why->reply && why->loss >= least && why->text.rfind(start, 0) == 0) return move;
                break;
            }
            SDL_Delay(5);
        }
    }
    return std::nullopt;
}

void playMove(const chess::Move& move, bool flipped) {
    for (const int square : {move.from, move.to}) {
        const int file = flipped ? 7 - square % 8 : square % 8, rank = flipped ? square / 8 : 7 - square / 8;
        touch(file * 90 + 45, rank * 90 + 45);
    }
}

// Attend que condition devienne vraie.
bool until(const std::function<bool()>& condition, int milliseconds = 8000) {
    for (int i = 0; i < milliseconds / 50 && !condition(); ++i) wait(50);
    return condition();
}

void testDaily() {
    Screen* const home = screen();
    fillHistory();
    app->settings.puzzleRating = 950;
    app->settings.puzzlesSolved = 41;
    app->settings.puzzlesFailed = 19;
    // Des résultats inégaux : le clouage est le point faible.
    const std::pair<const char*, const char*> results[] = {{"fork", "1101111011"}, {"pin", "0100100"}, {"mateIn1", "111111101111"}, {"mateIn2", "1101011"}, {"hangingPiece", "11011101"},
                                                           {"skewer", "01101"}, {"backRankMate", "1111"}, {"rookEndgame", "0010110"}, {"promotion", "10111"}};
    for (const auto& [theme, outcomes] : results) for (const char* c = outcomes; *c != 0; ++c) app->settings.noteTheme(theme, *c == '1');
    require(app->settings.themePercent("backRankMate") == -1 && app->settings.themePercent("pin") == 28, "réussite par thème");

    // Un problème raté : le chat explique, et il reviendra.
    Puzzle puzzle;
    std::optional<chess::Move> bad;
    std::mt19937 random(7);
    for (int i = 0; i < 40 && !bad; ++i) {
        require(app->puzzles.pick("fork", 1000 + i * 10, {}, random, puzzle), "un problème");
        GameRecord record(puzzle.start);
        record.play(puzzle.moves[0]);
        bad = blunderIn(record, puzzle.moves[1]);
    }
    require(bad.has_value(), "un coup qui perd une pièce");
    const bool flipped = puzzle.start.sideToMove == chess::Color::White;
    enter(makePuzzlesScreen(std::vector<Puzzle>{puzzle}));
    require(until([&] { return screen()->record() != nullptr && screen()->record()->size() == 1; }), "l'adversaire commence");
    wait(300);
    shot("p01-probleme");
    playMove(*bad, flipped);
    require(screen()->record()->size() == 1, "le coup faux n'entre pas dans la partie");
    wait(3500);
    shot("p02-pourquoi");
    press(Action::Confirm);
    require(app->revisions.knows(puzzle.id) && app->revisions.duePuzzles(today()).empty() && app->revisions.duePuzzles(today() + 1).size() == 1, "il reviendra demain");
    wait(200);
    for (std::size_t ply = 1; ply < puzzle.moves.size(); ply += 2) {
        playMove(puzzle.moves[ply], flipped);
        if (puzzle.moves[ply].promotion != chess::PieceType::Empty) press(Action::Confirm);
        const std::size_t wanted = std::min(ply + 2, puzzle.moves.size());
        require(until([&] { return screen()->record()->size() == wanted; }), "la solution se joue après l'explication");
        wait(250);
    }
    shot("p03-reviendra");
    back();
    // Deux autres, à revoir aujourd'hui, et un déjà compris.
    for (const auto& [theme, before] : {std::pair{"mateIn2", 1}, {"pin", 4}}) {
        Puzzle other;
        require(app->puzzles.pick(theme, 1100, {}, random, other), "un autre");
        app->revisions.puzzle(other.id, false, today() - before, "2026-12-2" + std::to_string(before));
        if (before == 4) app->revisions.puzzle(other.id, false, today() - 1, "2026-12-28");
    }
    addMistake();
    enter(makeMistakesScreen());
    wait(100);
    press(Action::R);
    shot("p04-problemes-rates");
    press(Action::Plus);
    require(until([&] { return screen()->record() != nullptr && screen()->record()->size() == 1; }), "la révision des problèmes commence");
    inspect("révision d'un problème");
    back();
    back();

    enter(makeProfileScreen());
    shot("p05-profil");
    press(Action::R);
    shot("p06-competences");
    back();
    back();

    // La séance, d'un bout à l'autre.
    app->settings.coursesDone = {"valeur", "mat-pat", "speciaux", "debuter"};
    app->settings.endgameBest = {};
    app->daily.days = {today() - 5, today() - 4, today() - 2, today() - 1};
    app->daily.day = 0;
    require(screen() == home, "à l'accueil");
    app->frame({});
    press(Action::Down);
    while (!app->middleOf(BotGame)) press(Action::Up);
    for (int i = 0; i < 3; ++i) press(Action::Down);
    shot("p07-accueil");
    openEntry(Today);
    Screen* const daily = screen();
    require(daily != home, "la séance s'ouvre");
    const std::vector<Daily::Step> steps = app->daily.steps;
    require(steps.size() == 4 && steps[0] == Daily::Mistakes, "quatre étapes");
    shot("p08-seance");
    for (const Daily::Step step : steps) {
        press(Action::Plus);
        wait(300);
        require(screen() != daily, "l'étape s'ouvre");
        const std::string name = "étape " + std::to_string(step);
        if (step == Daily::Mistakes) {
            for (int i = 0; i < app->daily.mistakes; ++i) {
                press(Action::Y);
                wait(250);
                press(Action::Confirm);
                wait(100);
            }
        } else if (step == Daily::Opening) {
            const GameRecord* line = screen()->record();
            for (int i = 0; i < 40 && !line->atEnd(); ++i) press(Action::R);
            press(Action::Confirm);
            wait(300);
            press(Action::Y);
            for (int i = 0; i < 40 && !screen()->record()->atEnd(); ++i) press(Action::R);
            shot("p09-seance-ouverture");
            press(Action::Confirm);
        } else if (step == Daily::Puzzles) {
            for (int i = 0; i < Daily::PuzzlesAsked; ++i) {
                require(until([&] { return screen()->record() != nullptr && screen()->record()->size() == 1; }), "problème de la séance");
                if (i == 1) shot("p10-seance-probleme");
                press(Action::Y);
                wait(100);
                press(Action::Confirm);
                wait(100);
            }
        } else if (step == Daily::Lesson) {
            playCourse(*courseNamed(app->daily.course), false);
        } else {
            const Endgame& endgame = *endgameNamed(app->daily.endgame);
            app->daily.complete(Daily::Endgame);
            require(endgame.name != nullptr, "une finale");
            back();
        }
        wait(200);
        require(screen() == daily, "retour à la séance après " + name);
        require(app->daily.done[step], "faite : " + name);
        if (step == Daily::Opening) shot("p11-seance-milieu");
    }
    wait(3300);  // le dernier message s'efface
    shot("p12-seance-finie");
    require(app->daily.finished() && app->daily.streak(today()) == 3, "trois jours de suite");
    back();
    shot("p13-accueil-fini");
    Daily again;
    again.load(dataDirectory);
    require(again.day == today() && again.finished() && again.days == app->daily.days, "la séance est enregistrée");

    // Une ouverture sue, puis la suite contre un bot.
    app->settings.bot = "anna";
    const Lesson& lesson = openingLessons().front();
    enter(makeLessonScreen(lesson));
    wait(300);
    press(Action::Y);
    for (int i = 0; i < 40 && !screen()->record()->atEnd(); ++i) press(Action::R);
    shot("p14-jouer-la-suite");
    const std::size_t known = screen()->record()->size();
    Screen* const recital = screen();
    press(Action::Y);
    wait(300);
    require(screen() != recital && screen()->record()->size() >= known, "la partie part de la position apprise");
    shot("p15-suite-contre-un-bot");
    press(Action::Back);
    press(Action::Right);
    press(Action::Confirm);
    wait(100);
    back();
    require(screen() == home, "retour à l'accueil");
    forgetGames();
}

void testFirstSteps() {
    Screen* const home = screen();
    // Une personne qui débute commence par les pièces.
    openEntry(Courses);
    Screen* const menu = screen();
    app->settings.coursesDone = {"piece-tour"};
    app->frame({});
    shot("q01-les-pieces");
    for (const Course& course : courseGroups().front().courses) {
        enter(makeCourseScreen(course));
        shot("q02-" + std::string(course.key));
        playCourse(course, true);
        if (app->dialogOpen()) {
            press(Action::Right);
            press(Action::Confirm);
        }
        require(screen() == menu && app->settings.coursesDone.count(course.key) == 1, "leçon d'une pièce");
    }
    // Attraper les souris sans se presser, puis demander de l'aide.
    enter(makeCourseScreen(*courseNamed("piece-tour")));
    press(Action::R);
    tapMove("a1b1");
    press(Action::X);
    shot("q03-souris-indice");
    for (const char* move : {"b1b6", "b6a6", "a6f6"}) tapMove(move);
    shot("q04-souris-plus-long");
    back();
    // Un pion qui passe à côté d'une souris ne reviendra pas la chercher.
    enter(makeCourseScreen(*courseNamed("piece-pion")));
    press(Action::R);
    tapMove("e2e3");
    shot("q05-souris-echappee");
    press(Action::Y);
    require(screen()->record()->size() == 0 && miceLeft(screen()->record()->last()) == 3, "recommencer les souris");
    back();
    // Dans une leçon aussi, un coup faux est expliqué.
    enter(makeCourseScreen(*courseNamed("valeur")));
    press(Action::R);
    press(Action::R);
    tapMove("d1d5");
    wait(3500);
    shot("q06-lecon-pourquoi");
    press(Action::Confirm);
    tapMove("d1a4");
    require(screen()->record()->size() == 1, "réessayer après l'explication");
    back();
    back();
    require(screen() == home, "retour à l'accueil");
}

void testEndgames() {
    Screen* const home = screen();
    app->settings.endgameBest = {{"deux-tours", 9}, {"dame", 0}};
    openEntry(Finals);
    Screen* const menu = screen();
    require(menu != home, "la liste des finales");
    shot("r01-finales");
    press(Action::Minus);
    inspect("trier les finales");
    back();
    // Meilleur coup selon Stockfish, comme le ferait quelqu'un qui sait.
    const auto best = [] {
        const GameRecord& record = *screen()->record();
        return evaluate(record, record.size(), 60000, 1500, 1, nullptr).best;
    };
    app->settings.endgameBest = {};
    enter(makeEndgameScreen(*endgameNamed("deux-tours")));
    wait(300);
    shot("r02-finale");
    for (int i = 0; i < 40 && app->settings.endgameBest.empty(); ++i) {
        const std::size_t size = screen()->record()->size();
        playMove(*best(), false);
        until([&] { return screen()->record()->size() == size + 2 || !app->settings.endgameBest.empty(); });
        wait(200);
        if (i == 2) shot("r03-finale-en-cours");
        if (i == 2) {
            const std::size_t played = screen()->record()->size();
            for (int k = 0; k < 2; ++k) press(Action::L);
            require(screen()->record()->view() == played - 2, "revoir les coups d'une finale");
            for (int k = 0; k < 4; ++k) press(Action::R);
            require(screen()->record()->size() == played && screen()->record()->atEnd(), "avancer trop loin ne change pas de position");
        }
    }
    require(app->settings.endgameBest.count("deux-tours") == 1 && app->settings.endgameBest["deux-tours"] > 0, "mat trouvé contre Stockfish");
    shot("r04-finale-reussie");
    back();
    // Donner sa dame : la victoire s'échappe, X reprend le coup.
    enter(makeEndgameScreen(*endgameNamed("dame-pion")));
    wait(300);
    const chess::Position start = screen()->record()->at(0);
    std::optional<chess::Move> lost;
    for (const chess::Move& move : chess::legalMoves(start)) {
        chess::Position after = start;
        chess::Undo undo;
        chess::makeMove(after, move, undo);
        if (start.squares[static_cast<std::size_t>(move.from)].type != chess::PieceType::Queen || chess::isCapture(start, move)) continue;
        for (const chess::Move& answer : chess::legalMoves(after)) if (answer.to == move.to && answer.promotion == chess::PieceType::Empty) lost = move;
    }
    require(lost.has_value(), "une dame à donner");
    playMove(*lost, false);
    wait(2500);
    shot("r05-victoire-echappee");
    press(Action::X);
    require(screen()->record()->size() == 0, "coup repris");
    back();
    enter(makeEndgameScreen(*endgameNamed("philidor")));
    wait(300);
    shot("r06-nulle-a-tenir");
    back();
    back();
    require(screen() == home, "retour à l'accueil");
}

void testWarning() {
    forgetGames();
    app->settings.trainAids = {true, true, true, false, true, true};
    app->settings.bot = "malo";
    enter(makeTrainingScreen());
    shot("s01-entrainement");
    app->pop();
    app->frame({});
    GameSetup setup;
    setup.training = true;
    setup.opponent = "malo";
    enter(makeGameScreen(setup));
    wait(300);
    const GameRecord& record = *screen()->record();
    playMove(*chess::parseUci("e2e4"), false);
    require(record.size() == 0, "le coup attend l'avis du chat");
    require(until([&] { return record.size() == 1; }), "un bon coup passe tout seul");
    require(until([&] { return record.size() == 2; }), "le bot répond");
    std::optional<chess::Move> bad;
    for (int i = 0; i < 8 && !bad; ++i) {
        bad = blunderIn(record, {}, 25);
        if (bad) break;
        const std::size_t size = record.size();
        playMove(*evaluate(record, size, 60000, 1500, 1, nullptr).best, false);
        require(until([&] { return record.size() == size + 2; }), "la partie avance");
    }
    require(bad.has_value(), "une gaffe possible");
    const std::size_t size = record.size();
    playMove(*bad, false);
    wait(3500);
    require(record.size() == size, "la gaffe n'est pas encore jouée");
    shot("s02-vraiment");
    press(Action::Confirm);
    require(record.size() == size && app->middleOf(630) == std::nullopt, "reprendre le coup");
    wait(200);
    playMove(*bad, false);
    require(until([&] { return app->middleOf(630).has_value(); }), "il prévient encore");
    press(Action::Down);
    press(Action::Confirm);
    require(record.size() == size + 1, "jouer quand même");
    require(until([&] { return record.size() == size + 2; }), "le bot répond à la gaffe");
    wait(1500);
    inspect("après la gaffe");
    app->settings.trainAids[AidWarning] = false;
    playMove(chess::legalMoves(record.last()).front(), false);
    require(record.size() == size + 3, "sans avertissement, le coup part aussitôt");
    app->pop();
    app->frame({});
    forgetGames();
}

// Les compétences : comptées depuis l'historique, montrées dans le profil, fêtées quand un niveau tombe.
void testSkillsPage() {
    const auto finish = [](const char* line, chess::Color human) {
        FinishedGame game;
        game.opponent = "malo";
        game.human = human;
        game.result = human == chess::Color::White ? chess::Result::WhiteWins : chess::Result::BlackWins;
        game.reason = chess::EndReason::Checkmate;
        game.start = chess::toFen(chess::initialPosition());
        for (const chess::Move& move : chess::parsePgn(line).moves) game.moves += (game.moves.empty() ? "" : " ") + chess::toUci(move);
        return app->history.add(game);
    };
    const char* const opera = "e4 e5 Nf3 d6 d4 Bg4 dxe5 Bxf3 Qxf3 dxe5 Bc4 Nf6 Qb3 Qe7 Nc3 c6 Bg5 b5 Nxb5 cxb5 Bxb5+ Nbd7 O-O-O Rd8 Rxd7 Rxd7 Rd1 Qe6 Bxd7+ Nxd7 Qb8+ Nxb8 Rd8#";
    const char* const berger = "e4 e5 Bc4 Nc6 Qh5 Nf6 Qxf7#";
    fillHistory();
    for (int i = 0; i < 6; ++i) finish(i % 2 == 0 ? opera : berger, chess::Color::White);
    std::map<std::string, int> wanted = {{"fork", 34}, {"pin", 12}, {"skewer", 6}, {"discoveredAttack", 3}, {"rookEndgame", 17}, {"hangingPiece", 85}};
    for (std::size_t i = 0; i < app->puzzles.size(); ++i) {
        Puzzle puzzle;
        if (!app->puzzles.read(i, puzzle)) continue;
        for (auto& [theme, left] : wanted) if (left > 0 && puzzle.hasTheme(theme)) { --left; app->settings.markSolved(puzzle.id); break; }
    }
    for (int i = 0; i < 25; ++i) app->settings.noteTheme("pin", i % 5 < 2);
    // Le reste, un peu de tout ; le clouage demeure le plus faible.
    const std::pair<const char*, const char*> results[] = {{"fork", "1101101011"}, {"hangingPiece", "110111011111"}, {"skewer", "01101"}, {"discoveredAttack", "101"}, {"mateIn1", "11111011"},
                                                           {"mateIn2", "0110101"}, {"backRankMate", "10110"}, {"rookEndgame", "0110101"}, {"promotion", "10111"}};
    for (const auto& [theme, outcomes] : results) for (const char* c = outcomes; *c != 0; ++c) app->settings.noteTheme(theme, *c == '1');
    // Comme après une mise à jour : un historique déjà rempli, et rien de compté.
    app->settings.beatenBots = {"malo", "nora", "mina", "zoe", "tal@1200", "tal@1600", "morphy@1200"};
    app->settings.coursesDone = {"piece-tour", "piece-fou", "fourchette"};
    app->settings.rushBest = {14, 22, 31};
    app->settings.pathStars = "3323231";
    app->settings.famousBest = {{"morphy", 80}, {"tal", 60}, {"fischer", 71}, {"carlsen", 55}};
    app->daily.days = {90, 91, 92, 95, 96};
    std::filesystem::remove(dataDirectory + "/competences.txt");
    std::filesystem::remove(dataDirectory + "/succes.txt");
    app->skills = Skills();
    app->skills.load(dataDirectory);
    app->achievements = Achievements();
    app->achievements.load(dataDirectory);
    wait(1500);  // l'accueil compte une partie par image
    require(!app->toasting(), "les succès déjà gagnés ne se fêtent pas");
    require(Achievements::count(*app, BeatBots) == 4 && Achievements::count(*app, BeatPlayers) == 2 && Achievements::count(*app, FollowPath) == 17 && Achievements::count(*app, KeepStreak) == 3, "les succès lisent la progression");
    require(app->skills.total(SkillMate) == 6 && app->skills.total(SkillCastle) == 3, "l'historique est compté : " + std::to_string(app->skills.total(SkillMate)) + " mats, " + std::to_string(app->skills.total(SkillCastle)) + " roques");
    require(app->skills.takeRaised().empty(), "le passé ne se fête pas");
    // Les problèmes et l'entraînement servent à progresser : ils ne comptent ni ici, ni dans « À travailler ».
    const int forks = app->skills.total(SkillFork), endings = app->skills.total(SkillEndgame);
    int extra = 0;
    for (std::size_t i = 0; i < app->puzzles.size() && extra < 40; ++i) {
        Puzzle puzzle;
        if (app->puzzles.read(i, puzzle) && puzzle.hasTheme("fork") && app->settings.solvedIds.count(puzzle.id) == 0) app->settings.markSolved(puzzle.id), ++extra;
    }
    app->settings.endgameBest["deux-tours"] = 9;
    app->skills.update(*app);
    require(extra == 40 && app->skills.total(SkillFork) == forks && app->skills.total(SkillEndgame) == endings, "un problème ou une finale d'exercice ne compte pas");
    {
        FinishedGame played = app->history.games().back();
        const GameRecord record = recordOf(played);
        Verdict verdict;
        verdict.moves.resize(record.size());
        verdict.moves[record.size() - 1].before = chess::MateScore - 1;  // un mat en un, trouvé
        const auto known = app->settings.themeResults;
        for (const auto kind : {FinishedGame::Training, FinishedGame::Hotseat}) {
            played.kind = kind;
            learnFrom(*app, played, record, verdict);
            require(app->settings.themeResults == known, "ni l'entraînement ni une partie à deux ne disent quoi travailler");
        }
        for (const auto kind : {FinishedGame::Bot, FinishedGame::Lichess}) {
            played.kind = kind;
            const auto before = app->settings.themeResults;
            learnFrom(*app, played, record, verdict);
            require(app->settings.themeResults != before && app->settings.themeResults["mateIn1"].back() == '1', "une partie contre un bot ou en ligne, si");
        }
        app->settings.themeResults = known;
    }
    enter(makeProfileScreen());
    shot("t01-profil");
    press(Action::R);
    shot("t02-competences");
    press(Action::Right);
    shot("t03-fourchette");
    press(Action::Down);
    press(Action::Down);
    press(Action::Down);
    inspect("dernière rangée");
    Screen* const abilities = screen();
    app->push(makeAchievementsScreen());
    app->frame({});
    shot("t06-succes");
    // Chaque succès mène là où il se gagne.
    Screen* const grid = screen();
    for (int id = 0; id < AchievementCount; ++id) {
        press(Action::Confirm);
        require(screen() != grid, std::string("ouvre : ") + achievementList()[static_cast<std::size_t>(id)].name);
        while (screen() != grid) {
            app->pop();
            app->frame({});
        }
        if (id == 5) shot("t07-succes-parcours");
        if (id % 3 < 2) press(Action::Right);
        else if (id + 1 < AchievementCount) for (const Action way : {Action::Down, Action::Left, Action::Left}) press(way);
    }
    back();
    require(screen() == abilities, "les succès ont leur page");
    press(Action::R);
    shot("t04-a-travailler");
    press(Action::R);
    for (const Action way : {Action::Down, Action::Down, Action::Right}) press(way);
    Screen* const page = screen();
    press(Action::Confirm);
    require(screen() == page, "le roque se gagne en jouant");
    press(Action::Left);
    press(Action::Confirm);
    require(screen() != page, "le sacrifice a ses problèmes");
    back();
    require(screen() == page, "retour aux compétences");
    app->pop();
    app->frame({});
    app->pop();
    app->frame({});

    // Le dixième mat fait passer au niveau suivant, une seule fois.
    const int before = app->skills.total(SkillMate), level = app->skills.level(SkillMate);
    int games = 0;
    while (app->skills.level(SkillMate) == level && ++games < 200) {
        finish(berger, chess::Color::White);
        app->skills.update(*app);
    }
    require(app->skills.level(SkillMate) == level + 1 && app->skills.total(SkillMate) == before + games, "un niveau de plus : " + std::to_string(before) + " puis " + std::to_string(app->skills.total(SkillMate)));
    gatherNews(*app);
    require(app->news.size() == 1 && app->news.front().skill == SkillMate, "le niveau gagné est annoncé");
    wait(1300);
    require(app->news.empty() && app->toasting(), "et se montre au menu");
    shot("t05-niveau-gagne");
    require(app->skills.takeRaised().empty(), "fêté une seule fois");
    // Une partie supprimée libère son numéro : la suivante compte quand même, et rien n'est compté deux fois.
    const int mates = app->skills.total(SkillMate);
    app->history.remove(app->history.games().back().id);
    app->skills.update(*app);
    finish(berger, chess::Color::White);
    app->skills.update(*app);
    app->skills.update(*app);
    require(app->skills.total(SkillMate) == mates + 1, "la partie suivante compte");
    // Un succès ne se fête qu'au menu, une fois, et seulement au déblocage, au Lynx et au Lion ; il est gardé même si le compte redescend.
    until([] { return !app->toasting(); });
    Screen* const home = screen();
    app->settings.coursesDone.insert({"clouage", "enfilade", "roque"});
    const auto silent = [](const std::string& why) {
        require(!until([] { return app->toasting(); }, 1500), why);
    };
    silent("un petit grade ne se fête pas");
    app->push(makeProfileScreen());
    app->frame({});
    app->settings.coursesDone.insert({"a", "b", "c", "d", "e", "f", "g"});
    silent("rien hors du menu");
    back();
    require(screen() == home && until([] { return app->toasting(); }, 3000), "fêté au retour au menu");
    shot("t08-succes-gagne");
    until([] { return !app->toasting(); });
    silent("un seul message");
    // Débloqué pendant une partie, un succès se montre sur son affiche de fin, et le menu ne le répète pas.
    {
        app->settings.famousBest.insert({"succes-en-partie", 100});
        for (int i = 0; i < 30; ++i) app->settings.famousBest.insert({"partie-" + std::to_string(i), 100});
        GameSetup setup;
        setup.opponent = "malo";
        app->push(makeGameScreen(setup));
        wait(250);
        tapMove("e2e4");
        require(until([] { return screen()->record() != nullptr && screen()->record()->size() == 2; }), "Malo répond");
        for (const Action action : {Action::Plus, Action::Left, Action::Confirm, Action::Right, Action::Confirm}) press(action);
        require(app->news.empty() && !app->toasting(), "rien avant l'affiche");
        wait(2200);
        shot("t17-succes-affiche");
        require(app->news.empty() && !app->toasting(), "le succès est sur l'affiche");
        back();
        require(screen() == home, "retour au menu");
        silent("le menu ne répète pas l'affiche");
        app->settings.famousBest = {{"morphy", 80}, {"tal", 60}, {"fischer", 71}, {"carlsen", 55}};
    }
    app->settings.coursesDone.clear();
    require(app->achievements.level(*app, FinishLessons) == 4, "un succès gagné reste gagné");
    Achievements kept;
    kept.load(dataDirectory);
    require(kept.level(*app, FinishLessons) == 4, "succès enregistrés");
    enter(makeProfileScreen());
    shot("t09-profil-succes");
    press(Action::Up);
    shot("t10-profil-choix");
    Screen* const profile = screen();
    press(Action::Confirm);
    require(screen() != profile, "la rangée ouvre les succès");
    back();
    back();
    Skills reread;
    reread.load(dataDirectory);
    reread.update(*app);
    require(reread.total(SkillMate) == mates + 1 && reread.level(SkillFork) == app->skills.level(SkillFork), "enregistré");
    // Les huit grades à la fois, du chaton au lion.
    for (const Achievement& one : achievementList()) require(one.steps.front() > 0 && std::is_sorted(one.steps.begin(), one.steps.end(), std::less_equal<int>()), std::string("paliers : ") + one.name);
    for (int grade = 1; grade <= GradeCount; ++grade) for (const char* kind : {"grade/", "grade/medaille-"}) require(app->gfx.drawing(kind + std::to_string(grade)) != nullptr, "dessin de grade");
    app->settings.beatenBots = {"malo", "nora", "mina", "zoe", "tal@1200", "morphy@1200", "fischer@1200", "carlsen@1200", "anand@1200"};
    app->settings.coursesDone = {"piece-tour"};
    app->settings.pathStars = std::string(50, '3') + "2";
    app->settings.famousBest.clear();
    for (int i = 0; i < 16; ++i) app->settings.famousBest["partie-" + std::to_string(i)] = 70;
    app->daily.days.clear();
    for (int day = 60; day < 95; ++day) app->daily.days.push_back(day);
    std::filesystem::remove(dataDirectory + "/succes.txt");
    app->achievements = Achievements();
    app->achievements.load(dataDirectory);
    app->achievements.watch(*app);
    require(app->achievements.unlocked(*app) == 8 && app->achievements.latest(*app).front() == ReplayFamous && app->achievements.progress(*app, ReplayFamous) == 1, "sans ordre connu, le plus haut grade devant");
    app->settings.coursesDone.insert({"piece-fou", "fourchette"});
    app->achievements.watch(*app);
    require(app->achievements.takeRaised() < 0 && app->achievements.latest(*app).front() == FinishLessons, "le dernier gagné passe devant");
    kept = Achievements();
    kept.load(dataDirectory);
    require(kept.latest(*app) == app->achievements.latest(*app), "l'ordre est enregistré");
    const auto strip = [](const std::string& name) {
        app->push(makeProfileScreen());
        app->frame({});
        shot(name);
        press(Action::Up);
        press(Action::Right);
        shot(name + "-premier");
        for (int i = 0; i < 3; ++i) press(Action::Right);
        shot(name + "-quatrieme");
        Screen* const here = screen();
        press(Action::Confirm);
        require(screen() != here, "la case ouvre son succès");
        shot(name + "-ouvert");
        app->pop();
        app->pop();
        app->frame({});
    };
    strip("t11-profil-huit");
    // Trois succès seulement, puis aucun : les cases restantes montrent les suivants, verrouillés.
    const Settings full = app->settings;
    const std::vector<int> days = app->daily.days;
    const auto only = [&](bool some) {
        app->settings.beatenBots.clear();
        app->settings.famousBest.clear();
        app->settings.pathStars.clear();
        app->settings.solvedIds.clear();
        app->settings.rushBest = {0, 0, 0};
        app->settings.coursesDone.clear();
        if (some) {
            app->settings.beatenBots = {"malo"};
            app->settings.coursesDone = {"piece-tour", "piece-fou", "fourchette"};
        }
        app->daily.days = some ? std::vector<int>{94} : std::vector<int>{};
        std::filesystem::remove(dataDirectory + "/succes.txt");
        app->achievements = Achievements();
        app->achievements.load(dataDirectory);
        app->achievements.watch(*app);
    };
    only(true);
    require(app->achievements.unlocked(*app) == 3, "trois succès");
    strip("t13-profil-trois");
    only(false);
    require(app->achievements.unlocked(*app) == 0, "aucun succès");
    strip("t14-profil-aucun");
    until([] { return !app->toasting(); });
    app->settings.coursesDone = {"piece-tour"};
    require(until([] { return app->toasting(); }, 3000), "un premier succès se fête");
    shot("t16-succes-debloque");
    app->settings = full;
    app->daily.days = days;
    std::filesystem::remove(dataDirectory + "/succes.txt");
    app->achievements = Achievements();
    app->achievements.load(dataDirectory);
    app->achievements.watch(*app);
    until([] { return !app->toasting(); });
    // Le profil se déplie dans le menu, avec ou sans partie en attente.
    Screen* const menu = screen();
    for (const auto& [entry, name] : {std::pair{Profile, "profil"}, {Rewards, "succes"}, {Abilities, "competences"}}) {
        openEntry(entry);
        require(screen() != menu, std::string("le menu ouvre : ") + name);
        back();
        shot(std::string("t15-menu-") + name);
    }
    SavedGame waiting;
    waiting.setup.bot = false;
    app->saved.keep(waiting);
    app->frame({});
    openEntry(Rewards);
    back();
    shot("t15-menu-reprise");
    for (int i = 0; i < 20; ++i) press(Action::Down);
    require(screen() == menu, "on fait le tour du menu");
    forgetGames();
    app->push(makeAchievementsScreen());
    app->frame({});
    for (const Theme& theme : themes()) {
        app->settings.theme = theme.key;
        app->applyTheme();
        app->frame({});
        shot(std::string("t12-grades-") + theme.key);
    }
    app->settings.theme = themes().front().key;
    app->applyTheme();
    app->pop();
    app->frame({});
    forgetGames();
}

// Les mouvements : chaque page finit exactement comme sans eux, en un temps connu, et une touche les abrège.
std::string bytesOf(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}

void testPassages() {
    constexpr Uint32 Step = 17;
    const char* const wanted = std::getenv("PAWS_FILM");  // aperçu : une image gardée sur tant
    const int film = wanted != nullptr ? std::max(1, std::atoi(wanted)) : 0;
    const char* const only = std::getenv("PAWS_SCENES");  // « menu,listes, » : ces scènes seulement
    int picture = 0;
    std::string scene;
    std::ofstream track;  // les bruits de l'aperçu : scène, image, nom
    if (film > 0) track.open(captures + "/film-sons.txt");
    const auto next = [&](const Input& input = {}) {
        const std::vector<std::string>& heardSoFar = app->audio.heard;
        const std::size_t before = heardSoFar.size();
        require(app->frame(input), "l'application s'est fermée");
        for (std::size_t i = before; film > 0 && i < heardSoFar.size(); ++i) track << scene << ' ' << picture << ' ' << heardSoFar[i] << '\n';
        if (film > 0 && picture++ % film == 0 && (only == nullptr || std::strstr(only, (scene + ',').c_str()) != nullptr)) {
            char number[16];
            std::snprintf(number, sizeof number, "-%04d.png", (picture - 1) / film);
            app->gfx.screenshot(captures + "/film-" + scene + number);
        }
    };
    const auto act = [&](Action action) {
        Input input;
        input.action = action;
        next(input);
    };
    const auto rest = [&](int milliseconds) { for (int i = 0; i * static_cast<int>(Step) < milliseconds; ++i) next(); };
    const auto passes = [&](int expected, const std::string& what) {
        int lasted = 0;
        require(app->passage.running(), what + " : pas de passage");
        for (; app->passage.running() && lasted < 3000; lasted += Step) next();
        require(std::abs(lasted - expected) <= 3 * static_cast<int>(Step), what + " : " + std::to_string(lasted) + " ms au lieu de " + std::to_string(expected));
        rest(700);
        const std::string moved = captures + "/passage-a.png", still = captures + "/passage-b.png";
        require(app->gfx.screenshot(moved), "capture");
        app->motion.still = true;
        app->frame({});
        require(app->gfx.screenshot(still), "capture");
        app->motion.still = false;
        require(bytesOf(moved) == bytesOf(still), what + " : la page arrivée diffère de la page posée");
    };
    app->step = Step;
    app->motion.still = false;
    fillHistory();
    // Les parties ajoutées gagnent des niveaux : au menu, chaque nouvelle passe avant les mesures.
    for (int calm = 0; calm < 120; calm = app->toasting() ? 0 : calm + 1) app->frame({});
    // Du haut en bas du menu, comme à la manette ; down : combien d'entrées plus bas que la page d'avant.
    const auto walk = [&](Action action, int times) {
        Input input;
        input.action = action;
        app->motion.still = true;
        for (int i = 0; i < times; ++i) app->frame(input), app->frame({});
        app->motion.still = false;
    };
    const struct { const char* name; int down; } pages[] = {{"bots", 0}, {"adeux", 1}, {"seance", 2}, {"finales", 3}, {"lecons", 1}, {"ouvertures", 1}, {"profil", 2}, {"reglages", 3}};
    for (const auto& page : pages) {
        scene = std::string(page.name) + "-aller";
        picture = 0;
        walk(Action::Down, page.down);
        rest(200);
        deafen();
        act(Action::Confirm);
        require(heard("passage-aller"), "quitter le menu s'entend");
        passes(860, scene);
        // L'image gardée de la page qui part est la page posée, jauges pleines.
        app->passage.leave(*app);
        app->gfx.begin();
        app->gfx.scrap(0, {0, 0, ScreenWidth, ScreenHeight}, {0, 0, ScreenWidth, ScreenHeight});
        require(app->gfx.screenshot(captures + "/passage-a.png"), "capture");
        require(bytesOf(captures + "/passage-a.png") == bytesOf(captures + "/passage-b.png"), scene + " : la page qui part diffère de la page posée");
        scene = std::string(page.name) + "-retour";
        picture = 0;
        deafen();
        act(Action::Back);
        require(heard("passage-retour"), "revenir au menu s'entend");
        passes(860, scene);
    }
    walk(Action::Up, 13);
    // Entre deux pages ordinaires, le passage est court.
    scene = "legere";
    picture = 0;
    app->push(makeSettingsScreen());
    next();
    passes(860, "réglages");
    deafen();
    app->push(makeCreditsScreen());
    next();
    passes(340, "crédits");
    act(Action::Back);
    require(!heard("passage-aller") && !heard("passage-retour") && heard("retour") && heard("passage-leger"), "entre deux pages, un clic et un frôlement");
    passes(340, "retour aux réglages");
    act(Action::R);
    passes(340, "apparence");
    // Une touche abrège le passage et agit tout de suite.
    act(Action::Back);
    next();
    require(app->passage.running(), "le retour a son passage");
    act(Action::Down);
    require(!app->passage.running(), "une touche l'abrège");
    // Le menu : familles, mot du chat, lunettes, question.
    scene = "menu";
    picture = 0;
    rest(500);
    for (int i = 0; i < 9; ++i) act(Action::Down), rest(i == 8 ? 700 : 420);
    act(Action::Plus);
    rest(800);
    act(Action::Right);
    rest(300);
    act(Action::Back);
    rest(400);
    // Sur les leçons, il porte déjà ses lunettes : il les garde.
    scene = "lunettes";
    picture = 0;
    app->motion.still = true;
    for (int i = 0; i < 16 && !app->pose.glasses; ++i) app->frame([] { Input input; input.action = Action::Down; return input; }()), app->frame({});
    app->motion.still = false;
    require(app->pose.glasses, "le chat met ses lunettes pour les leçons");
    rest(300);
    act(Action::Confirm);
    passes(860, "leçons avec lunettes");
    act(Action::Back);
    passes(860, "retour des leçons");
    scene = "listes";
    picture = 0;
    app->push(makeCoursesScreen());
    next();
    rest(900);
    for (int i = 0; i < 2; ++i) act(Action::Down), rest(260);
    for (int i = 0; i < 2; ++i) act(Action::R), rest(500);
    act(Action::Back);
    rest(900);
    app->push(makeOpeningsScreen());
    next();
    rest(900);
    for (int i = 0; i < 9; ++i) act(Action::Down), rest(i < 6 ? 260 : 120);
    act(Action::Back);
    rest(900);
    app->push(makeBotsScreen());
    next();
    rest(900);
    for (const Action action : {Action::Right, Action::Right, Action::Up, Action::Left, Action::R}) act(action), rest(300);
    act(Action::Back);
    rest(900);
    // Les jauges : elles se remplissent à l'arrivée, et celle du volume suit la touche.
    scene = "jauges";
    picture = 0;
    app->push(makeStrengthsScreen());
    next();
    rest(1700);
    act(Action::Back);
    rest(900);
    scene = "volumes";
    picture = 0;
    app->push(makeSettingsScreen());
    next();
    rest(1000);
    act(Action::Down);
    rest(300);
    const int volume = app->settings.effects;
    for (const Action action : {Action::Right, Action::Right, Action::Left, Action::Left, Action::Left, Action::Right}) act(action), rest(260);
    require(app->settings.effects == volume, "le volume revient où il était");
    act(Action::Back);
    rest(900);
    scene = "message";
    picture = 0;
    app->toast("Séance terminée, à demain !");
    rest(2600);
    app->motion.still = true;
    app->step = 0;
    forgetGames();
}

void testTutorialLanguages() {
    for (const Language& item : languages()) {
        const std::string code = item.code;
        const bool system = code == "ru" || code == "ja" || code == "ko" || code.rfind("zh", 0) == 0;
        if (system && std::getenv("PAWS_POLICE") == nullptr) continue;  // comme testLanguages
        app->settings.language = code;
        app->applyLanguage();
        tutorialSteps("81-" + code + "-");
        app->push(makeSettingsScreen());
        app->frame({});
        shot("81-" + code + "-reglages");
        app->pop();
        app->frame({});
    }
}

// La toute première ouverture : la page de bienvenue se présente seule, puis plus jamais sans qu'on la demande.
void testTutorial() {
    const auto stored = [] {
        std::ifstream file(dataDirectory + "/reglages.ini");
        return std::string(std::istreambuf_iterator<char>(file), {});
    };
    require(!app->settings.tutorialSeen, "première ouverture");
    Screen* step = screen();
    const auto moved = [&](const std::string& what) {
        require(screen() != step, what);
        step = screen();
    };
    shot("80-bienvenue");
    tap(2);
    moved("le menu");
    require(app->middleOf(102).has_value(), "le tuto se ferme sur le menu");
    require(app->settings.tutorialSeen && stored().find("tutoriel=1") != std::string::npos, "le tuto ne reviendra pas tout seul");
    Settings again;
    again.load(dataDirectory);
    require(again.tutorialSeen, "relu à l'ouverture suivante");
    std::filesystem::create_directories(dataDirectory + "/ancien");
    std::ofstream(dataDirectory + "/ancien/reglages.ini") << "effets=3\n";
    Settings older;
    older.load(dataDirectory + "/ancien");
    require(older.tutorialSeen, "une application déjà utilisée ne montre pas le tuto");
    Settings fresh;
    fresh.load(dataDirectory + "/absent");
    require(!fresh.tutorialSeen, "sans réglages, c'est la première ouverture");
    // Rejoué depuis les réglages, puis passé.
    openEntry(Preferences);
    step = screen();
    tap(21);
    moved("la page de bienvenue se revoit");
    shot("80-bienvenue-revue");
    tap(0);
    moved("jouer contre un bot depuis le tuto");
    shot("80-vers-les-bots");
    press(Action::Back);
    require(app->middleOf(21).has_value(), "retour aux réglages");
    press(Action::Back);
}

void testQuit() {
    require(press(Action::Plus), "Plus demande confirmation");
    press(Action::Right);
    require(!press(Action::Confirm), "confirmer doit fermer l'application");
}

}  // namespace

int main(int argc, char** argv) {
    captures = argc > 1 ? argv[1] : "captures";
    const std::string part = argc > 2 ? argv[2] : "jeu";
    const std::string user = argc > 3 ? argv[3] : "";
    std::filesystem::create_directories(captures);
    const std::string data = (std::filesystem::temp_directory_path() / ("pawsandpawns-tests-" + part + user)).string();
    std::filesystem::remove_all(data);
    dataDirectory = data;
    int status = 0;
    {
        App instance;
        app = &instance;
        std::string error;
        try {
            if (part != "tuto") {  // le tuto ne se présente qu'à la toute première ouverture
                std::filesystem::create_directories(data);
                std::ofstream(data + "/reglages.ini") << "tutoriel=1\n";
            }
            require(instance.initialize({std::string(SOURCE_DIR) + "/assets", data, data + "/skins"}, true,
                                        !user.empty(), error), error);
            const char* wanted = std::getenv("PAWS_LANGUE");
            app->settings.language = wanted != nullptr ? wanted : "fr";  // pas celle de la machine
            app->applyLanguage();
            app->motion.still = true;  // seule la partie « passages » regarde les mouvements
            app->sureTaps = false;     // les contrôles touchent plus vite qu'un doigt
            app->lively = false;       // un clin d'œil changerait deux images comparées
            shot("01-accueil");
            if (part.rfind("langues", 0) == 0) {  // « langues-de » : une seule
                testLanguages(part.size() > 8 ? part.substr(8) : "");
            } else if (part == "ecrans") {
                testScreens();
            } else if (part == "themes") {
                testThemes();
            } else if (part == "jeu") {
                testHotseat();
                testTwoPads();
                testPaces();
                testResign();
                testResume();
                testFoolsMate();
            } else if (part == "entrainement") {
                testTraining();
            } else if (part == "seance") {
                testDaily();
            } else if (part == "debuter") {
                testFirstSteps();
            } else if (part == "finales") {
                testEndgames();
                testWarning();
            } else if (part == "competences") {
                testSkillsPage();
            } else if (part == "lecons") {
                testCourses();
            } else if (part.rfind("progres-", 0) == 0) {  // « progres-de » : une seule langue
                app->settings.language = part.substr(8);
                app->applyLanguage();
                fillHistory();
                app->revisions.opening(openingLessons()[0].name, false, today() - 1);
                testProgressTexts("71-" + part.substr(8) + "-", false);
            } else if (part == "progres") {
                testProgress();
            } else if (part == "passages") {
                testPassages();
            } else if (part == "tuto-langues") {
                testTutorialLanguages();
            } else if (part == "tuto") {
                testTutorial();
            } else if (part == "sons") {
                testSounds();
            } else if (part == "adversaires") {
                testOpponents();
            } else if (part == "bots") {
                testBotGame();
            } else if (part == "bilan") {
                testReview();
            } else if (part == "etude") {
                testDoubleTap();
                testPuzzles();
                testOpenings();
            } else if (part == "lichess") {  // à la main, avec un pseudo : passe par le réseau
                require(!user.empty(), "cette partie demande le réseau");
                testLichessLibrary();
            } else {
                testSettings();
                testOnlineScreens(user);
                testOnlineGame();
            }
            testQuit();
            for (const std::string& flaw : flaws) std::cerr << flaw << '\n';
            require(flaws.empty(), std::to_string(flaws.size()) + " défauts d'affichage");
            require(app->audio.unknown.empty(), "son absent : " + (app->audio.unknown.empty() ? std::string() : *app->audio.unknown.begin()));
            std::cout << "Tests de l'application réussis\n";
        } catch (const std::exception& failure) {
            instance.gfx.screenshot(captures + "/echec.png");
            std::cerr << "ÉCHEC : " << failure.what() << '\n';
            status = 1;
        }
        instance.shutdown();
    }
    SDL_Quit();
    return status;
}
