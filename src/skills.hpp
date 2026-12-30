#pragma once

#include "game_record.hpp"

#include <array>
#include <string>
#include <vector>

class App;

// Compétences : ce que la personne réussit, en partie et aux problèmes, avec des niveaux à gagner.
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

class Skills {
public:
    static constexpr int PreciseGame = 80;  // précision d'une partie propre, en %

    void load(const std::string& directory);
    // Compte les parties finies qui ne l'étaient pas encore, most au plus, et les problèmes résolus.
    void update(const App& app, int most = 1000);
    void addBrilliant(int count);  // trouvés par le bilan d'une partie
    std::vector<int> takeRaised();  // compétences montées de niveau depuis le dernier appel

    int games(int skill) const { return games_[static_cast<std::size_t>(skill)]; }
    int puzzles(int skill) const { return puzzles_[static_cast<std::size_t>(skill)]; }
    int total(int skill) const { return games(skill) + puzzles(skill); }
    int level(int skill) const;  // 0 à 5
    int next(int skill) const;   // le prochain palier, ou le dernier

private:
    void save() const;

    std::string directory_;
    SkillTally games_{}, puzzles_{}, known_{};
    int last_ = 0;         // dernière partie comptée
    std::size_t solved_ = static_cast<std::size_t>(-1);  // problèmes résolus au dernier compte
    bool fresh_ = true;    // premier lancement : le passé ne se fête pas
};
