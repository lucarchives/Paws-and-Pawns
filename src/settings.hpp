#pragma once

#include <array>
#include <map>
#include <set>
#include <string>
#include <unordered_set>

// Aides du mode Entraînement, activables une par une.
enum TrainAid { AidReview, AidMoves, AidThreats, AidBest, AidPremoves, AidWarning, AidCount };

// Type de partie locale : mode, puis choix du temps, par rang dans les listes de screen_pace.cpp.
constexpr int ClockChoices = 6, BlitzChoices = 4;
struct Pace {
    enum { Classic, Blitz, Chess960 };
    int mode = Classic;
    int clock = 0;  // sans limite
    int blitz = 0;  // le blitz garde son propre choix
};

// Réglages et progression, enregistrés en clair dans le dossier de l'application.
struct Settings {
    std::string theme = "chesshire";
    std::string board = "theme";
    std::string pieces = "chats";
    int effects = 6, music = 6;  // volumes, de 0 (coupé) à VolumeSteps
    std::string language;   // code de lang.hpp ; vide : langue de la console
    bool localNotation = true;  // initiales des pièces dans la langue choisie
    bool coordinates = true;
    std::string chesscomUser;
    bool animations = true;
    bool tutorialSeen = false;  // faux à la toute première ouverture
    bool legalMoves = true;  // points sur les cases accessibles
    std::string bot = "nora";
    int botColor = 0;       // 0 blancs, 1 noirs, 2 hasard
    std::array<bool, AidCount> trainAids{true, true, true, false, true, true};
    int trainSide = 0;      // 0 blancs, 1 noirs, 2 les deux, 3 hasard
    Pace botPace, hotseatPace;
    int hotseatSide = 0;    // couleur du joueur 1 : 0 blancs, 1 noirs, 2 hasard
    bool autoRotate = false;
    bool twoPads = false;   // à deux : une manette par joueur
    int puzzleRating = 1000;
    int sorting = 1;        // listes de leçons : 0 ordre du cours, 1 facile d'abord, 2 difficile d'abord
    std::array<bool, 3> shownLevels{true, true, true};  // difficultés affichées
    int puzzleLevel = 2;    // problèmes par thème : 1 plus faciles, 2 à son niveau, 3 plus durs
    int puzzlesSolved = 0;
    int puzzlesFailed = 0;
    int puzzleStreak = 0;
    int bestStreak = 0;
    std::unordered_set<std::string> solvedIds;
    std::set<std::string> beatenBots;
    std::set<std::string> coursesDone;  // leçons terminées
    std::array<int, 3> rushBest{};  // contre la montre : 3 min, 5 min, survie
    std::map<std::string, int> famousBest;  // partie célèbre : meilleur pourcentage de coups trouvés
    std::map<std::string, int> endgameBest;  // finale réussie : en combien de coups, 0 avec de l'aide
    std::map<std::string, std::string> themeResults;  // par thème, dans les parties analysées : les dernières occasions, « 1 » trouvée, « 0 » ratée
    std::string pathStars;  // un chiffre de 0 à 3 par niveau du parcours

    void load(const std::string& directory);
    bool save() const;
    const std::string& directory() const { return directory_; }
    int levelStars(int level) const {
        return level < static_cast<int>(pathStars.size()) ? pathStars[level] - '0' : 0;
    }
    static constexpr std::size_t ThemeMemory = 20, ThemeNeeded = 5;
    void noteTheme(const std::string& theme, bool found);
    int themePercent(const std::string& theme) const;  // -1 : trop peu d'occasions pour le dire
    void setLevelStars(int level, int stars);  // garde le meilleur résultat
    void markSolved(const std::string& id);

private:
    std::string directory_;
};
