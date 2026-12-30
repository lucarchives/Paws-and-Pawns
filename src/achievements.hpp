#pragma once

#include <array>
#include <string>
#include <vector>

class App;

// Succès : un par aspect de l'application, avec huit grades, du chaton au lion.
enum AchievementId { BeatBots, BeatPlayers, PlayTogether, PlayOnline, SolvePuzzles, FollowPath, BeatClock, KnowOpenings, FinishLessons, ReplayFamous, KeepStreak, FixMistakes, AchievementCount };

constexpr int GradeCount = 8;
const char* gradeName(int grade);  // 1 à 8

struct Achievement {
    const char* name;
    const char* detail;
    std::array<int, GradeCount> steps;
};
const std::vector<Achievement>& achievementList();

// Tout se lit dans ce que l'application enregistre déjà ; seuls le grade atteint et l'ordre des gains sont gardés.
class Achievements {
public:
    void load(const std::string& directory);
    static int count(const App& app, int id);
    int level(const App& app, int id) const;  // son grade, 0 à 8
    int next(const App& app, int id) const;   // le prochain palier, ou le dernier
    float progress(const App& app, int id) const;  // le compte sur le prochain palier, de 0 à 1
    void watch(const App& app);  // garde les grades gagnés, et retient celui à fêter
    int takeRaised();            // ce succès, une seule fois, ou -1
    std::vector<int> latest(const App& app) const;  // les derniers gagnés d'abord, puis ceux encore verrouillés
    int unlocked(const App& app) const;

private:
    void save() const;

    std::string directory_;
    std::array<int, AchievementCount> known_{}, order_{};  // order_ : rang du dernier gain, 0 avant le premier
    int gains_ = 0, raised_ = -1;
    bool fresh_ = true;  // premier lancement : le passé ne se fête pas
};
