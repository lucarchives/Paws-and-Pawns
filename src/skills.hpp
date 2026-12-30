#pragma once

#include "game_record.hpp"

#include <array>
#include <string>
#include <utility>
#include <vector>

class App;
struct FinishedGame;
struct Verdict;

// Compétences : ce que la personne réussit dans ses parties contre un bot ou en ligne, avec des niveaux à gagner.
// Les problèmes, les leçons et l'entraînement servent à progresser : ils ne comptent pas.
enum SkillId { SkillMate, SkillFork, SkillPin, SkillSkewer, SkillDiscovery, SkillWon, SkillSacrifice, SkillCastle, SkillPromotion, SkillPassing, SkillEndgame, SkillPrecision, SkillCount };

struct Skill {
    const char* name;
    const char* detail;
    std::array<int, 5> steps;         // combien de réussites pour chaque niveau
    std::vector<const char*> themes;  // problèmes qui la font travailler
};
const std::vector<Skill>& skillList();
const char* skillRank(int level);  // 1 à 5

using SkillTally = std::array<int, SkillCount>;
// Ce que side a réussi sur l'échiquier : fourchettes, clouages, mat...
SkillTally skillsIn(const GameRecord& record, chess::Color side);

// Ce qu'une partie analysée dit de chaque thème de problème : trouvé (true) ou laissé passer (false), dans l'ordre des coups.
std::vector<std::pair<std::string, bool>> themesIn(const GameRecord& record, const Verdict& verdict, chess::Color side);

// Le premier bilan d'une partie : ses coups brillants vont aux compétences, ses thèmes à « À travailler ».
void learnFrom(App& app, const FinishedGame& game, const GameRecord& record, const Verdict& verdict);

class Skills {
public:
    static constexpr int PreciseGame = 80;  // précision d'une partie propre, en %

    void load(const std::string& directory);
    // Compte les parties finies qui ne l'étaient pas encore, most au plus.
    void update(const App& app, int most = 1000);
    void addBrilliant(int count);  // trouvés par le bilan d'une partie
    std::vector<int> takeRaised();  // compétences montées de niveau depuis le dernier appel

    int total(int skill) const { return games_[static_cast<std::size_t>(skill)]; }
    int level(int skill) const;  // 0 à 5
    int next(int skill) const;   // le prochain palier, ou le dernier

private:
    void save() const;

    std::string directory_;
    SkillTally games_{}, known_{};
    int last_ = 0;         // dernière partie comptée
    bool fresh_ = true;    // premier lancement : le passé ne se fête pas
};
