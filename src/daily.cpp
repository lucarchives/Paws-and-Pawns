#include "daily.hpp"

#include "app.hpp"
#include "courses.hpp"
#include "endgames.hpp"
#include "files.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cstdlib>

void Daily::load(const std::string& directory) {
    directory_ = directory;
    std::ifstream file(directory + "/seance.txt");
    for (std::string line; std::getline(file, line);) {
        const std::vector<std::string> f = splitFields(line);
        if (f.size() < 2) continue;
        if (f[0] == "jour") day = std::atoi(f[1].c_str());
        else if (f[0] == "erreurs") mistakes = std::max(0, std::atoi(f[1].c_str()));
        else if (f[0] == "ouverture" && f.size() == 3) opening = f[1], recital = f[2] == "1";
        else if (f[0] == "lecon") course = f[1];
        else if (f[0] == "finale") endgame = f[1];
        else if (f[0] == "etape" && f.size() == 3) {
            const int step = std::atoi(f[1].c_str());
            if (step < 0 || step >= StepCount || std::find(steps.begin(), steps.end(), step) != steps.end()) continue;
            steps.push_back(static_cast<Step>(step));
            done[static_cast<std::size_t>(step)] = f[2] == "1";
        } else if (f[0] == "faite") days.push_back(std::atoi(f[1].c_str()));
    }
    // Une clé qui n'existe plus : la séance se prépare à nouveau.
    const auto has = [&](Step step) { return std::find(steps.begin(), steps.end(), step) != steps.end(); };
    if ((has(Opening) && lessonNamed(opening) == nullptr) || (has(Lesson) && courseNamed(course) == nullptr) || (has(Endgame) && endgameNamed(endgame) == nullptr)) day = 0;
}

bool Daily::save() const {
    std::ostringstream all;
    all << "jour\t" << day << "\nerreurs\t" << mistakes << "\nouverture\t" << opening << '\t' << recital << "\nlecon\t" << course << "\nfinale\t" << endgame << '\n';
    for (const Step step : steps) all << "etape\t" << step << '\t' << done[step] << '\n';
    for (const int one : days) all << "faite\t" << one << '\n';
    return replaceFile(directory_ + "/seance.txt", all.str());
}

void Daily::plan(const App& app, int today) {
    if (day == today) return;
    day = today;
    steps.clear();
    done = {};
    opening.clear();
    course.clear();
    endgame.clear();
    recital = false;

    mistakes = std::min<int>(MistakesAsked, static_cast<int>(app.revisions.dueMistakes(today).size()));
    if (mistakes > 0) steps.push_back(Mistakes);

    // Une ouverture à réciter, sinon la plus facile qui reste à découvrir.
    for (const std::string& name : app.revisions.dueOpenings(today)) {
        if (lessonNamed(name) == nullptr) continue;
        opening = name;
        recital = true;
        break;
    }
    for (int level = 1; level <= 3 && opening.empty(); ++level) {
        for (const ::Lesson& lesson : openingLessons()) {
            if (levelOf(lesson.level) != level || app.revisions.openings().count(lesson.name) > 0) continue;
            opening = lesson.name;
            break;
        }
    }
    if (!opening.empty()) steps.push_back(Opening);
    steps.push_back(Puzzles);

    // Une leçon, et une finale un jour sur trois ou quand toutes les leçons sont faites.
    for (const CourseGroup& group : courseGroups()) {
        // Qui joue déjà n'a pas besoin qu'on lui montre comment vont les pièces.
        if (&group == &courseGroups().front() && (app.settings.puzzlesSolved + app.settings.puzzlesFailed >= 10 || app.history.games().size() >= 3)) continue;
        for (const Course& one : group.courses) if (course.empty() && app.settings.coursesDone.count(one.key) == 0) course = one.key;
    }
    for (const ::Endgame& one : endgames()) if (endgame.empty() && app.settings.endgameBest.count(one.key) == 0) endgame = one.key;
    if (!endgame.empty() && (course.empty() || today % 3 == 0)) steps.push_back(Endgame);
    else if (!course.empty()) steps.push_back(Lesson);
    save();
}

void Daily::complete(Step step) {
    done[step] = true;
    if (finished() && (days.empty() || days.back() != day)) days.push_back(day);
    if (days.size() > 60) days.erase(days.begin(), days.end() - 60);
    save();
}

bool Daily::finished() const {
    return !steps.empty() && std::all_of(steps.begin(), steps.end(), [&](Step step) { return done[step]; });
}

int Daily::minutes() const {
    int total = 0;
    for (const Step step : steps) if (!done[step]) total += step == Mistakes ? mistakes : step == Opening ? (recital ? 2 : 4) : step == Puzzles ? 4 : 3;
    return total;
}

int Daily::streak(int today) const {
    if (days.empty() || days.back() < today - 1) return 0;
    int count = 0;
    for (auto one = days.rbegin(); one != days.rend() && *one == days.back() - count; ++one) ++count;
    return count;
}
