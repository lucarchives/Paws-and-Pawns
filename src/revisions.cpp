#include "revisions.hpp"

#include "files.hpp"
#include "game_record.hpp"
#include "review.hpp"

#include <algorithm>
#include <stdexcept>

namespace {

// Même position, quels que soient les compteurs de coups.
std::string keyOf(const std::string& fen) { return chess::positionKey(chess::positionFromFen(fen)); }

}  // namespace

void Revisions::load(const std::string& directory) {
    directory_ = directory;
    mistakes_.clear();
    openings_.clear();
    puzzles_.clear();
    std::ifstream errors(directory + "/erreurs.txt");
    for (std::string line; std::getline(errors, line);) {
        const std::vector<std::string> f = splitFields(line);
        if (f.size() != 11 || f[10] != "fin") continue;
        try {
            Mistake mistake{f[0], f[1], f[2], std::stoi(f[3]), f[4], f[5], f[6], std::stoi(f[7]), {std::clamp(std::stoi(f[8]), 0, Card::Steps - 1), std::stoi(f[9])}};
            const chess::Position position = chess::positionFromFen(mistake.position);
            const auto best = chess::parseUci(mistake.best), played = chess::parseUci(mistake.played);
            if (best && played && chess::isLegal(position, *best) && chess::isLegal(position, *played)) mistakes_.push_back(std::move(mistake));
        } catch (const std::exception&) {
            // Ligne abîmée : on garde les autres.
        }
    }
    std::ifstream failed(directory + "/problemes_rates.txt");
    for (std::string line; std::getline(failed, line);) {
        const std::vector<std::string> f = splitFields(line);
        if (f.size() != 6 || f[5] != "fin" || f[0].empty()) continue;
        try {
            puzzles_.push_back({f[0], f[1], std::stoi(f[2]), {std::clamp(std::stoi(f[3]), -1, Card::Steps - 1), std::stoi(f[4])}});
        } catch (const std::exception&) {
        }
    }
    std::ifstream lessons(directory + "/ouvertures.txt");
    for (std::string line; std::getline(lessons, line);) {
        const std::vector<std::string> f = splitFields(line);
        if (f.size() != 4 || f[3] != "fin") continue;
        try {
            openings_[f[0]] = {std::clamp(std::stoi(f[1]), 0, Card::Steps - 1), std::stoi(f[2])};
        } catch (const std::exception&) {
        }
    }
}

void Revisions::saveMistakes() const {
    std::ostringstream all;
    for (const Mistake& m : mistakes_) {
        all << m.position << '\t' << m.played << '\t' << m.best << '\t' << m.before << '\t' << m.quality << '\t' << oneField(m.opponent) << '\t'
            << m.date << '\t' << m.seen << '\t' << m.card.step << '\t' << m.card.due << "\tfin\n";
    }
    replaceFile(directory_ + "/erreurs.txt", all.str());
}

void Revisions::saveOpenings() const {
    std::ostringstream all;
    for (const auto& [name, card] : openings_) all << name << '\t' << card.step << '\t' << card.due << "\tfin\n";
    replaceFile(directory_ + "/ouvertures.txt", all.str());
}

void Revisions::savePuzzles() const {
    std::ostringstream all;
    for (const FailedPuzzle& p : puzzles_) all << p.id << '\t' << p.date << '\t' << p.seen << '\t' << p.card.step << '\t' << p.card.due << "\tfin\n";
    replaceFile(directory_ + "/problemes_rates.txt", all.str());
}

bool Revisions::knows(const std::string& id) const {
    return std::any_of(puzzles_.begin(), puzzles_.end(), [&](const FailedPuzzle& p) { return p.id == id; });
}

void Revisions::puzzle(const std::string& id, bool success, int day, const std::string& date) {
    if (id.empty()) return;
    auto known = std::find_if(puzzles_.begin(), puzzles_.end(), [&](const FailedPuzzle& p) { return p.id == id; });
    if (known == puzzles_.end()) {
        if (success) return;
        puzzles_.push_back({id, {}, 0, {}});
        known = puzzles_.end() - 1;
    } else if (success && (known->card.due > day || known->learned())) {
        return;
    }
    if (!success) {
        ++known->seen;
        known->date = date;
    }
    known->card.answer(success, day);
    while (puzzles_.size() > Most) {
        const auto old = std::find_if(puzzles_.begin(), puzzles_.end(), [](const FailedPuzzle& p) { return p.learned(); });
        puzzles_.erase(old == puzzles_.end() ? puzzles_.begin() : old);
    }
    savePuzzles();
}

void Revisions::forgetPuzzle(const std::string& id) {
    puzzles_.erase(std::remove_if(puzzles_.begin(), puzzles_.end(), [&](const FailedPuzzle& p) { return p.id == id; }), puzzles_.end());
    savePuzzles();
}

std::vector<std::string> Revisions::duePuzzles(int day) const {
    std::vector<const FailedPuzzle*> due;
    for (const FailedPuzzle& puzzle : puzzles_) if (!puzzle.learned() && puzzle.card.due <= day) due.push_back(&puzzle);
    std::stable_sort(due.begin(), due.end(), [](const FailedPuzzle* a, const FailedPuzzle* b) { return a->card.due < b->card.due; });
    std::vector<std::string> ids;
    for (const FailedPuzzle* puzzle : due) ids.push_back(puzzle->id);
    return ids;
}

namespace {

// Ce qu'une erreur apprend, en points de chances de gain ; 0 : rien à en tirer.
double lesson(const Verdict& verdict, std::size_t index, int sign) {
    const ReviewedMove& move = verdict.moves[index];
    const double before = winChance(sign * move.before), after = winChance(sign * move.after);
    if (before < 12) return 0;                    // la partie était déjà perdue
    double worth = move.loss;
    if (after > 85) worth *= 0.4;                 // toujours gagné ensuite
    if (chess::isMate(sign * move.before) && sign * move.before > 0 && chess::mateIn(sign * move.before) <= 3) worth *= 1.3;
    if (index < verdict.evaluations.size()) {     // un seul bon coup : l'exercice est net
        const Evaluation& here = verdict.evaluations[index];
        if (here.hasSecond && before - winChance(here.second) >= 8) worth *= 1.25;
    }
    return worth;
}

}  // namespace

int Revisions::collect(const GameRecord& record, const Verdict& verdict, chess::Color human, const std::string& opponent, const std::string& date) {
    const int sign = human == chess::Color::White ? 1 : -1;
    const auto knownAt = [&](std::size_t ply) {
        const std::string key = chess::positionKey(record.at(ply));
        return std::find_if(mistakes_.begin(), mistakes_.end(), [&](const Mistake& m) { return keyOf(m.position) == key; });
    };
    struct Candidate { std::size_t ply; double worth; };
    std::vector<Candidate> all;
    std::size_t room = PerGame;
    std::vector<std::size_t> kept;
    for (std::size_t i = 0; i < verdict.moves.size() && i < record.size(); ++i) {
        if (record.at(i).sideToMove != human) continue;
        const auto known = knownAt(i);
        if (known != mistakes_.end() && known->date == date && known->opponent == opponent) {  // même partie analysée à nouveau
            if (room > 0) --room;
            kept.push_back(i);
            continue;
        }
        const ReviewedMove& move = verdict.moves[i];
        const bool wrong = move.quality == Quality::Mistake || move.quality == Quality::Miss || move.quality == Quality::Blunder;
        if (!wrong || !move.best || *move.best == record.moves()[i]) continue;
        // Déjà commise dans une autre partie : c'est elle qu'il faut revoir d'abord.
        const double worth = lesson(verdict, i, sign) * (known != mistakes_.end() ? 2 : 1);
        if (worth > 0) all.push_back({i, worth});
    }
    std::stable_sort(all.begin(), all.end(), [](const Candidate& a, const Candidate& b) { return a.worth > b.worth; });
    // La plus instructive, puis une autre si elle compte presque autant et n'est pas la suite du même moment.
    int added = 0;
    bool changed = false;
    double first = 0;
    for (const Candidate& one : all) {
        if (room == 0) break;
        const bool near = std::any_of(kept.begin(), kept.end(), [&](std::size_t ply) { return (ply > one.ply ? ply - one.ply : one.ply - ply) < 8; });
        if (near || one.worth < first * 0.5) continue;
        first = std::max(first, one.worth);
        kept.push_back(one.ply);
        --room;
        const ReviewedMove& move = verdict.moves[one.ply];
        if (const auto known = knownAt(one.ply); known != mistakes_.end()) {
            // Refaite dans une autre partie : elle n'était pas comprise.
            ++known->seen;
            known->date = date;
            known->opponent = opponent;
            known->card = {0, 0};
            changed = true;
            continue;
        }
        Mistake mistake;
        mistake.position = chess::toFen(record.at(one.ply));
        mistake.played = chess::toUci(record.moves()[one.ply]);
        mistake.best = chess::toUci(*move.best);
        mistake.before = sign * move.before;
        mistake.quality = qualityInfo(move.quality).key;
        mistake.opponent = opponent;
        mistake.date = date;
        mistake.seen = 1;
        mistakes_.push_back(std::move(mistake));
        ++added;
    }
    while (mistakes_.size() > Most) {
        auto old = std::find_if(mistakes_.begin(), mistakes_.end(), [](const Mistake& m) { return m.learned(); });
        mistakes_.erase(old == mistakes_.end() ? mistakes_.begin() : old);
    }
    if (added > 0 || changed) saveMistakes();
    return added;
}

std::vector<std::string> Revisions::dueMistakes(int day) const {
    std::vector<const Mistake*> due;
    for (const Mistake& mistake : mistakes_) if (!mistake.learned() && mistake.card.due <= day) due.push_back(&mistake);
    std::stable_sort(due.begin(), due.end(), [](const Mistake* a, const Mistake* b) { return a->card.due < b->card.due; });
    std::vector<std::string> positions;
    for (const Mistake* mistake : due) positions.push_back(mistake->position);
    return positions;
}

const Mistake* Revisions::find(const std::string& position) const {
    for (const Mistake& mistake : mistakes_) if (mistake.position == position) return &mistake;
    return nullptr;
}

void Revisions::answer(const std::string& position, bool success, int day) {
    for (Mistake& mistake : mistakes_) {
        if (mistake.position != position) continue;
        // Revue en avance : une réussite ne compte pas, sinon il suffirait de la refaire d'affilée.
        if (success && mistake.card.due > day) return;
        mistake.card.answer(success, day);
        return saveMistakes();
    }
}

void Revisions::forget(const std::string& position) {
    mistakes_.erase(std::remove_if(mistakes_.begin(), mistakes_.end(), [&](const Mistake& m) { return m.position == position; }), mistakes_.end());
    saveMistakes();
}

int Revisions::learned() const {
    return static_cast<int>(std::count_if(mistakes_.begin(), mistakes_.end(), [](const Mistake& m) { return m.learned(); }));
}

std::vector<std::string> Revisions::dueOpenings(int day) const {
    std::vector<std::pair<int, std::string>> due;
    for (const auto& [name, card] : openings_) if (card.due <= day) due.push_back({card.due, name});
    std::sort(due.begin(), due.end());
    std::vector<std::string> names;
    for (auto& entry : due) names.push_back(std::move(entry.second));
    return names;
}

void Revisions::opening(const std::string& name, bool success, int day) {
    const auto known = openings_.find(name);
    if (known != openings_.end() && success && known->second.due > day) return;
    openings_[name].answer(success, day);
    saveOpenings();
}
