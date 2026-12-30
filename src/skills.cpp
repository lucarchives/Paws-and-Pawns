#include "skills.hpp"

#include "ai.hpp"
#include "app.hpp"
#include "files.hpp"
#include "live_review.hpp"
#include "motifs.hpp"

#include <algorithm>
#include <cstdlib>

using chess::Color;
using chess::PieceType;
using chess::Position;

const std::vector<Skill>& skillList() {
    static const std::vector<Skill> list = {
        {"Échec et mat", "Mettre le roi adverse échec et mat.", {1, 10, 30, 80, 200}, {"mateIn1", "mateIn2", "mateIn3"}},
        {"Fourchette", "Attaquer deux pièces d'un seul coup.", {1, 8, 25, 60, 150}, {"fork"}},
        {"Clouage", "Bloquer une pièce devant une autre qui vaut plus.", {1, 8, 25, 60, 150}, {"pin"}},
        {"Enfilade", "Faire fuir une grosse pièce pour prendre celle de derrière.", {1, 5, 15, 40, 100}, {"skewer"}},
        {"Découverte", "Écarter une pièce pour en laisser attaquer une autre.", {1, 5, 15, 40, 100}, {"discoveredAttack"}},
        {"Pièce gagnée", "Prendre une pièce mal défendue.", {1, 10, 30, 80, 200}, {"hangingPiece"}},
        {"Sacrifice", "Donner une pièce pour obtenir mieux. Le bilan repère les coups brillants.", {1, 5, 15, 40, 100}, {"sacrifice"}},
        {"Roque", "Mettre son roi à l'abri.", {1, 5, 20, 50, 120}, {}},
        {"Promotion", "Mener un pion jusqu'au bout.", {1, 5, 15, 40, 100}, {"promotion"}},
        {"En passant", "Prendre un pion en passant.", {1, 3, 8, 20, 50}, {}},
        {"Finales", "Conclure quand il reste peu de pièces.", {1, 5, 15, 40, 100}, {"pawnEndgame", "rookEndgame"}},
        {"Précision", "Finir une partie à 80 % de précision ou plus, d'après le bilan.", {1, 5, 15, 40, 100}, {}},
    };
    return list;
}

const char* skillRank(int level) {
    static const char* const names[] = {"Chaton", "Chat", "Matou", "Lynx", "Tigre"};
    return names[std::clamp(level, 1, 5) - 1];
}

namespace {

int value(const Position& position, int square) {
    const PieceType type = position.squares[static_cast<std::size_t>(square)].type;
    return type == PieceType::King ? 10000 : type == PieceType::Empty ? 0 : chess::pieceValue(type);
}

}  // namespace

SkillTally skillsIn(const GameRecord& record, Color side) {
    static constexpr int Minor = 280;  // à partir du cavalier
    SkillTally tally{};
    for (std::size_t ply = 0; ply < record.size(); ++ply) {
        const Position &before = record.at(ply), &after = record.at(ply + 1);
        if (before.sideToMove != side) continue;
        const chess::Move& move = record.moves()[ply];
        if (chess::castlingOf(before, move).kingTo >= 0) {
            ++tally[SkillCastle];
            continue;
        }
        const bool capture = chess::isCapture(before, move);
        if (capture && before.squares[static_cast<std::size_t>(move.to)].type == PieceType::Empty) ++tally[SkillPassing];
        if (move.promotion != PieceType::Empty) ++tally[SkillPromotion];
        // Une pièce prise pour de bon ; reprendre après un échange n'en est pas une.
        const bool recapture = ply > 0 && record.moves()[ply - 1].to == move.to && chess::isCapture(record.at(ply - 1), record.moves()[ply - 1]);
        if (capture && !recapture && value(before, move.to) >= Minor && chess::exchangeValue(before, move) >= Minor) ++tally[SkillWon];

        if (chess::legalMoves(after).empty()) {
            if (chess::isInCheck(after, after.sideToMove)) ++tally[SkillMate];
            continue;
        }
        const Motifs motifs = motifsOf(before, move);
        tally[SkillFork] += motifs.fork();
        tally[SkillPin] += motifs.pinned >= 0;
        tally[SkillSkewer] += motifs.skewered >= 0;
        tally[SkillDiscovery] += motifs.uncovered >= 0;
    }
    return tally;
}

void Skills::load(const std::string& directory) {
    directory_ = directory;
    std::ifstream file(directory + "/competences.txt");
    for (std::string line; std::getline(file, line);) {
        const std::vector<std::string> f = splitFields(line);
        if (f.size() == 2 && f[0] == "partie") last_ = std::max(0, std::atoi(f[1].c_str())), fresh_ = false;
        if (f.size() != 4) continue;
        const int skill = std::atoi(f[1].c_str());
        if (f[0] != "competence" || skill < 0 || skill >= SkillCount) continue;
        games_[static_cast<std::size_t>(skill)] = std::max(0, std::atoi(f[2].c_str()));
        known_[static_cast<std::size_t>(skill)] = std::clamp(std::atoi(f[3].c_str()), 0, 5);
    }
}

void Skills::save() const {
    std::ostringstream all;
    all << "partie\t" << last_ << '\n';
    for (int i = 0; i < SkillCount; ++i) all << "competence\t" << i << '\t' << games(i) << '\t' << known_[static_cast<std::size_t>(i)] << '\n';
    replaceFile(directory_ + "/competences.txt", all.str());
}

void Skills::update(const App& app, int most) {
    const std::vector<FinishedGame>& all = app.history.games();
    const int newest = all.empty() ? 0 : all.back().id;
    bool changed = newest < last_;  // la dernière a été supprimée : son numéro resservira
    last_ = std::min(last_, newest);
    if (newest > last_) {
        for (const FinishedGame& game : all) {
            if (game.id <= last_) continue;
            if (most-- <= 0) break;
            last_ = game.id;
            changed = true;
            if (!game.sided || game.kind == FinishedGame::Training || game.kind == FinishedGame::Hotseat) continue;
            try {
                const SkillTally tally = skillsIn(recordOf(game), game.human);
                for (std::size_t i = 0; i < tally.size(); ++i) games_[i] += tally[i];
            } catch (const std::exception&) {
                // Une ligne abîmée n'empêche pas de compter les autres.
            }
        }
    }
    if (solved_ != app.settings.solvedIds.size()) {
        solved_ = app.settings.solvedIds.size();
        for (std::size_t i = 0; i < puzzles_.size(); ++i) puzzles_[i] = app.puzzles.count(skillList()[i].themes, app.settings.solvedIds);
    }
    const auto precise = std::count_if(all.begin(), all.end(), [](const FinishedGame& game) { return game.sided && game.kind != FinishedGame::Training && game.mine() >= PreciseGame; });
    changed = changed || games_[SkillPrecision] != precise || games_[SkillEndgame] != static_cast<int>(app.settings.endgameBest.size());
    games_[SkillPrecision] = static_cast<int>(precise);
    games_[SkillEndgame] = static_cast<int>(app.settings.endgameBest.size());
    if (fresh_) {
        if (last_ < newest) return;
        for (int i = 0; i < SkillCount; ++i) known_[static_cast<std::size_t>(i)] = level(i);
        fresh_ = false;
        changed = true;
    }
    if (changed) save();
}

void Skills::addBrilliant(int count) {
    if (count <= 0) return;
    games_[SkillSacrifice] += count;
    save();
}

std::vector<int> Skills::takeRaised() {
    std::vector<int> raised;
    if (fresh_) return raised;
    for (int i = 0; i < SkillCount; ++i) {
        int& known = known_[static_cast<std::size_t>(i)];
        if (level(i) <= known) continue;
        known = level(i);
        raised.push_back(i);
    }
    if (!raised.empty()) save();
    return raised;
}

int Skills::level(int skill) const {
    const auto& steps = skillList()[static_cast<std::size_t>(skill)].steps;
    return static_cast<int>(std::count_if(steps.begin(), steps.end(), [&](int step) { return total(skill) >= step; }));
}

int Skills::next(int skill) const { return skillList()[static_cast<std::size_t>(skill)].steps[static_cast<std::size_t>(std::min(4, level(skill)))]; }
