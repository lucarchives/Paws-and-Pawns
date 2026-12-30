#pragma once

#include <array>
#include <string>
#include <vector>

class App;

// La séance du jour : quelques exercices choisis au premier passage, les mêmes jusqu'au soir.
struct Daily {
    enum Step { Mistakes, Opening, Puzzles, Lesson, Endgame, StepCount };
    static constexpr int PuzzlesAsked = 5, MistakesAsked = 3, Week = 7;

    int day = 0;  // numéro du jour préparé
    std::vector<Step> steps;
    std::array<bool, StepCount> done{};
    int mistakes = 0;       // erreurs de partie à revoir
    std::string opening;    // nom de la leçon
    bool recital = false;   // ouverture déjà apprise : à réciter
    std::string course, endgame;  // clés
    std::vector<int> days;  // séances terminées, de la plus ancienne à la plus récente

    void load(const std::string& directory);
    void plan(const App& app, int today);  // sans effet si la séance du jour est déjà prête
    void complete(Step step);
    bool finished() const;
    int minutes() const;  // ce qui reste, à peu près
    int streak(int today) const;  // jours d'affilée, celui d'hier compris

private:
    bool save() const;
    std::string directory_;
};
