#include "achievements.hpp"

#include "app.hpp"
#include "bots.hpp"
#include "files.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <utility>

const std::vector<Achievement>& achievementList() {
    static const std::vector<Achievement> list = {
        {"Bots battus", "Battre un bot depuis le début, sans annuler de coup.", {1, 3, 5, 7, 10, 13, 16, 18}},
        {"Grands joueurs", "Battre un grand joueur, quel que soit son niveau.", {1, 2, 4, 6, 8, 11, 14, 16}},
        {"À deux", "Finir une partie à deux sur la console.", {1, 3, 8, 15, 30, 50, 75, 100}},
        {"En ligne", "Finir une partie en ligne sur Lichess.", {1, 3, 10, 20, 40, 70, 100, 150}},
        {"Problèmes", "Résoudre un problème, quel que soit le mode.", {1, 25, 75, 150, 300, 500, 1000, 2000}},
        {"Parcours", "Gagner des étoiles dans le parcours de problèmes.", {1, 15, 45, 90, 140, 190, 250, 300}},
        {"Contre la montre", "Battre son record de problèmes à la suite.", {3, 6, 10, 15, 20, 26, 32, 40}},
        {"Ouvertures", "Réciter une ouverture, puis encore au moins un jour plus tard.", {1, 3, 6, 10, 15, 21, 28, 36}},
        {"Leçons", "Terminer une leçon.", {1, 3, 6, 10, 15, 20, 25, 30}},
        {"Parties célèbres", "Rejouer une partie célèbre jusqu'au bout.", {1, 2, 4, 6, 8, 11, 14, 16}},
        {"Séance du jour", "Finir la séance plusieurs jours de suite.", {1, 2, 4, 7, 14, 21, 30, 60}},
        {"Erreurs comprises", "Réussir assez de fois une erreur ou un problème raté pour qu'il ne revienne plus.", {1, 3, 8, 15, 30, 50, 75, 100}},
    };
    return list;
}

const char* gradeName(int grade) {
    static const char* const names[GradeCount] = {"Chaton", "Chat", "Matou", "Lynx", "Guépard", "Panthère", "Tigre", "Lion"};
    return names[std::clamp(grade, 1, GradeCount) - 1];
}

int Achievements::count(const App& app, int id) {
    const Settings& s = app.settings;
    const auto finished = [&](FinishedGame::Kind kind) {
        const auto& games = app.history.games();
        return static_cast<int>(std::count_if(games.begin(), games.end(), [&](const FinishedGame& game) { return game.kind == kind; }));
    };
    switch (id) {
        case BeatBots: return static_cast<int>(beatenCount(s.beatenBots));
        case BeatPlayers: {
            std::set<std::string> players;
            for (const std::string& key : s.beatenBots) if (isPlayerKey(key)) players.insert(key.substr(0, key.find('@')));
            return static_cast<int>(players.size());
        }
        case PlayTogether: return finished(FinishedGame::Hotseat);
        case PlayOnline: return finished(FinishedGame::Lichess);
        case SolvePuzzles: return static_cast<int>(s.solvedIds.size());
        case FollowPath: {
            int stars = 0;
            for (const char star : s.pathStars) stars += star - '0';
            return stars;
        }
        case BeatClock: return *std::max_element(s.rushBest.begin(), s.rushBest.end());
        case KnowOpenings: {
            const auto& openings = app.revisions.openings();
            return static_cast<int>(std::count_if(openings.begin(), openings.end(), [](const auto& one) { return one.second.step >= 1; }));
        }
        case FinishLessons: return static_cast<int>(s.coursesDone.size());
        case ReplayFamous: return static_cast<int>(s.famousBest.size());
        case KeepStreak: {
            int best = 0, run = 0, last = 0;
            for (const int day : app.daily.days) {
                run = day == last + 1 ? run + 1 : 1;
                last = day;
                best = std::max(best, run);
            }
            return best;
        }
        default: {
            const auto& puzzles = app.revisions.puzzles();
            return app.revisions.learned() + static_cast<int>(std::count_if(puzzles.begin(), puzzles.end(), [](const FailedPuzzle& puzzle) { return puzzle.learned(); }));
        }
    }
}

void Achievements::load(const std::string& directory) {
    directory_ = directory;
    std::ifstream file(directory + "/succes.txt");
    for (std::string line; std::getline(file, line);) {
        const std::vector<std::string> f = splitFields(line);
        if (f.size() != 3) continue;
        const int id = std::atoi(f[0].c_str());
        if (id < 0 || id >= AchievementCount) continue;
        known_[static_cast<std::size_t>(id)] = std::clamp(std::atoi(f[1].c_str()), 0, GradeCount);
        gains_ = std::max(gains_, order_[static_cast<std::size_t>(id)] = std::max(0, std::atoi(f[2].c_str())));
        fresh_ = false;
    }
}

void Achievements::save() const {
    std::ostringstream all;
    for (std::size_t i = 0; i < known_.size(); ++i) all << i << '\t' << known_[i] << '\t' << order_[i] << '\n';
    replaceFile(directory_ + "/succes.txt", all.str());
}

int Achievements::level(const App& app, int id) const {
    const auto& steps = achievementList()[static_cast<std::size_t>(id)].steps;
    const int have = count(app, id);
    return std::max(known_[static_cast<std::size_t>(id)], static_cast<int>(std::count_if(steps.begin(), steps.end(), [&](int step) { return have >= step; })));
}

int Achievements::next(const App& app, int id) const {
    return achievementList()[static_cast<std::size_t>(id)].steps[static_cast<std::size_t>(std::min(GradeCount - 1, level(app, id)))];
}

float Achievements::progress(const App& app, int id) const {
    return level(app, id) == GradeCount ? 1.0F : std::min(1.0F, count(app, id) / static_cast<float>(next(app, id)));
}

void Achievements::watch(const App& app) {
    const auto gain = [&](int id) {
        known_[static_cast<std::size_t>(id)] = level(app, id);
        order_[static_cast<std::size_t>(id)] = ++gains_;
    };
    if (fresh_) {  // le passé d'un coup : on ne sait pas dans quel ordre, les plus hauts grades passent devant
        const std::vector<int> past = latest(app);
        for (int i = unlocked(app); i-- > 0;) gain(past[static_cast<std::size_t>(i)]);
        fresh_ = false;
        return save();
    }
    bool changed = false;
    for (int i = 0; i < AchievementCount; ++i) {
        const int before = known_[static_cast<std::size_t>(i)], now = level(app, i);
        if (now <= before) continue;
        gain(i);
        changed = true;
        // Seulement le déblocage, le Lynx à mi-chemin et le Lion ; de plusieurs, le plus haut.
        for (const int step : {1, 4, GradeCount}) if (before < step && now >= step && (raised_ < 0 || now > level(app, raised_))) raised_ = i;
    }
    if (changed) save();
}

int Achievements::takeRaised() { return std::exchange(raised_, -1); }

std::vector<int> Achievements::latest(const App& app) const {
    std::vector<std::array<int, 3>> list;  // ordre du gain, grade, succès
    for (int i = 0; i < AchievementCount; ++i) list.push_back({order_[static_cast<std::size_t>(i)], level(app, i), i});
    std::stable_sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a[0] != b[0] ? a[0] > b[0] : a[1] > b[1]; });
    std::vector<int> ids;
    for (const auto& one : list) ids.push_back(one[2]);
    return ids;
}

int Achievements::unlocked(const App& app) const {
    int count = 0;
    for (int i = 0; i < AchievementCount; ++i) count += level(app, i) > 0;
    return count;
}
