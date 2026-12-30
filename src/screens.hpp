#pragma once

#include "game_record.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class Screen;
struct Pace;
struct SDL_Rect;
struct Lesson;
struct Course;
struct Endgame;
struct PracticeStudy;
class App;
struct Puzzle;
struct SavedGame;
struct FinishedGame;
struct FamousGame;

struct GameSetup {
    bool bot = true;
    chess::Color human = chess::Color::White;  // à deux : couleur du joueur 1
    bool randomSide = false;                   // nouveau tirage à chaque partie
    std::string opponent;  // clé du bot
    bool autoRotate = false;
    bool twoPads = false;   // à deux : chacun sa manette
    bool training = false;  // bilan en direct, menaces, pré-coups
    int seconds = 0;    // par joueur ; 0 : sans pendule
    int increment = 0;  // secondes ajoutées à chaque coup
    bool chess960 = false;
    int startNumber = 0;  // parmi les 960
    chess::Position start = chess::initialPosition();
};

// Partie terminée à analyser.
struct ReviewSetup {
    struct Player {
        std::string name, detail, bot;
    };
    GameRecord record;
    Player white, black;
    std::string outcome;
    bool flipped = false;
    int game = 0;  // numéro dans l'historique, où ranger la précision
    std::optional<chess::Color> mine;  // camp dont les erreurs seront à revoir
    std::string opponent, date;
};

enum class PuzzleSource { Local, ChessComDaily, ChessComRandom, LichessDaily, Lichess };

// 0 blancs, 1 noirs ; tout autre choix est tiré au sort.
void chooseSide(App& app, GameSetup& setup, int side);
void setPace(GameSetup& setup, const Pace& pace);
void drawStart(App& app, GameSetup& setup);  // position de départ, tirée au sort en Chess960
std::string paceText(const Pace& pace);
std::string shortPace(const Pace& pace);  // « Aucune », « 5 min », « Chess960 »
void paceButton(App& app, const SDL_Rect& rect, const Pace& pace, bool focused, int id);
void randomBot(App& app);  // un autre bot que l'actuel
// Ce que le grand chat porte, à sa place sur la tête ; (x, y, s) comme pour le chat.
void drawThing(App& app, const std::string& name, float x, float y, float s);
void greet(App& app, const std::string& bot, int delay);  // sa voix, qui coupe celle du précédent
std::unique_ptr<Screen> makeHomeScreen();
std::unique_ptr<Screen> makeBotsScreen();
std::unique_ptr<Screen> makeHotseatScreen();
std::unique_ptr<Screen> makePaceScreen(Pace& pace);  // pace : dans app.settings
std::unique_ptr<Screen> makeTrainingScreen();
std::unique_ptr<Screen> makeCoursesScreen();
std::unique_ptr<Screen> makeStudiesScreen();  // exercices de Lichess
std::unique_ptr<Screen> makePracticeScreen(const PracticeStudy& study);
std::unique_ptr<Screen> makeCourseScreen(const Course& course);
std::unique_ptr<Screen> makeReviewScreen(ReviewSetup setup);
std::unique_ptr<Screen> makeGameScreen(const GameSetup& setup);
void resumeGame(App& app, SavedGame game);
// S'il reste une partie du même mode en attente, propose de la reprendre ; sinon, ou au refus, fresh.
void resumeOr(App& app, const GameSetup& mode, std::function<void()> fresh);
std::unique_ptr<Screen> makePuzzlesScreen();
std::unique_ptr<Screen> makePathScreen();
std::unique_ptr<Screen> makeLevelScreen(int level);  // cinq problèmes du parcours
std::unique_ptr<Screen> makePuzzleScreen(PuzzleSource source, const std::string& theme);
std::unique_ptr<Screen> makePuzzlesScreen(std::vector<Puzzle> queue);  // à la suite, sans classement
std::unique_ptr<Screen> makeSessionPuzzlesScreen(std::vector<Puzzle> queue);  // séance du jour : ratés et nouveaux mêlés
// revision : une fois jouée, on enchaîne avec la prochaine leçon à réviser.
std::unique_ptr<Screen> makeLessonScreen(const Lesson& lesson, bool revision = false);
const Lesson* lessonToRevise(const App& app);  // nullptr : rien à réviser aujourd'hui
std::unique_ptr<Screen> makeProfileScreen();
std::unique_ptr<Screen> makeHistoryScreen();
std::unique_ptr<Screen> makeMistakesScreen();
std::unique_ptr<Screen> makeMistakesReview(std::vector<std::string> positions);  // erreurs de partie, à la suite
std::unique_ptr<Screen> makeStrengthsScreen();
std::unique_ptr<Screen> makeAchievementsScreen(int chosen = 0);  // 0 compétences, 1 succès, 2 thèmes à travailler
void gatherNews(App& app);  // succès et compétences gagnés depuis la dernière fois, ajoutés à app.news
std::unique_ptr<Screen> makeDailyScreen();
std::unique_ptr<Screen> makeEndgamesScreen();
std::unique_ptr<Screen> makeEndgameScreen(const Endgame& endgame);
std::unique_ptr<Screen> makeRushScreen();  // problèmes contre la montre
std::unique_ptr<Screen> makeFamousGamesScreen();
void openFamousGame(App& app, const FamousGame& game);  // demande : deviner ou regarder
ReviewSetup reviewOf(const FinishedGame& game);
std::string opponentName(const FinishedGame& game);
std::unique_ptr<Screen> makeOpeningsScreen();
// Visite guidée d'une leçon, coup par coup.
std::unique_ptr<Screen> makeGuideScreen(const Lesson& lesson);
// Part de la position donnée de la leçon, ou du début sans leçon.
std::unique_ptr<Screen> makeExplorerScreen(const Lesson* lesson, std::size_t ply = 0, const chess::Move* reply = nullptr, GameRecord from = {});
std::unique_ptr<Screen> makeChessComScreen();
std::unique_ptr<Screen> makeLichessScreen();
std::unique_ptr<Screen> makeOnlineGameScreen();
std::unique_ptr<Screen> makeSettingsScreen();
std::unique_ptr<Screen> makeLanguageScreen(const App& app);
std::unique_ptr<Screen> makeTutorialScreen(bool replay = false);  // replay : depuis les réglages, et non à la première ouverture
std::unique_ptr<Screen> makeCreditsScreen();
std::unique_ptr<Screen> makeUpdateScreen();
std::unique_ptr<Screen> makeAppearanceScreen();
