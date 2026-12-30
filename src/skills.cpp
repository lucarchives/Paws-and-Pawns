#include "skills.hpp"

#include "ai.hpp"
#include "app.hpp"
#include "files.hpp"
#include "history.hpp"
#include "motifs.hpp"
#include "review.hpp"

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

// Une pièce prise pour de bon ; reprendre après un échange n'en est pas une.
bool winsPiece(const GameRecord& record, std::size_t ply, const chess::Move& move) {
    static constexpr int Minor = 280;  // à partir du cavalier
    const Position& before = record.at(ply);
    if (!chess::isCapture(before, move) || value(before, move.to) < Minor || chess::exchangeValue(before, move) < Minor) return false;
    return ply == 0 || record.moves()[ply - 1].to != move.to || !chess::isCapture(record.at(ply - 1), record.moves()[ply - 1]);
}

// Les pièces qui restent, rois et pions à part.
struct Remaining { int all = 0, rooks = 0; };
Remaining remaining(const Position& position) {
    Remaining left;
    for (const auto& piece : position.squares) {
        if (piece.type == PieceType::Empty || piece.type == PieceType::King || piece.type == PieceType::Pawn) continue;
        ++left.all;
        left.rooks += piece.type == PieceType::Rook;
    }
    return left;
}

bool isCheckmate(const Position& position) { return chess::legalMoves(position).empty() && chess::isInCheck(position, position.sideToMove); }

// Une tour ou une dame qui mate sur la dernière rangée.
bool onBackRank(const Position& before, const chess::Move& move) {
    const PieceType type = move.promotion != PieceType::Empty ? move.promotion : before.squares[static_cast<std::size_t>(move.from)].type;
    const int last = before.sideToMove == Color::White ? 7 : 0;
    const auto& king = before.squares;
    if ((type != PieceType::Rook && type != PieceType::Queen) || move.to / 8 != last) return false;
    for (int file = 0; file < 8; ++file) {
        const auto& piece = king[static_cast<std::size_t>(last * 8 + file)];
        if (piece.type == PieceType::King && piece.color != before.sideToMove) return true;
    }
    return false;
}

// Les parties qui comptent : contre un bot ou un grand joueur, et en ligne.
bool counts(const FinishedGame& game) { return game.sided && (game.kind == FinishedGame::Bot || game.kind == FinishedGame::Lichess); }

}  // namespace

SkillTally skillsIn(const GameRecord& record, Color side) {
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
        tally[SkillWon] += winsPiece(record, ply, move);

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

std::vector<std::pair<std::string, bool>> themesIn(const GameRecord& record, const Verdict& verdict, Color side) {
    std::vector<std::pair<std::string, bool>> seen;
    const int sign = side == Color::White ? 1 : -1;
    struct Ending { const char* theme; int moves = 0; bool clean = true; } pawns{"pawnEndgame"}, rooks{"rookEndgame"};
    for (std::size_t ply = 0; ply < record.size() && ply < verdict.moves.size(); ++ply) {
        const Position& before = record.at(ply);
        const ReviewedMove& judged = verdict.moves[ply];
        if (before.sideToMove != side || judged.quality == Quality::Theory || judged.quality == Quality::Forced) continue;
        const chess::Move& played = record.moves()[ply];
        const bool missed = judged.quality == Quality::Mistake || judged.quality == Quality::Miss || judged.quality == Quality::Blunder;
        if (const Remaining left = remaining(before); left.all == left.rooks) {
            Ending& ending = left.rooks > 0 ? rooks : pawns;
            ++ending.moves;
            ending.clean = ending.clean && !missed;
        }
        // Un mat à portée passe avant tout le reste.
        const int score = sign * judged.before, after = sign * judged.after;
        if (score > 0 && chess::isMate(score) && chess::mateIn(score) <= 3) {
            const int moves = chess::mateIn(score);
            const bool mated = isCheckmate(record.at(ply + 1)), found = mated || (moves > 1 && after > 0 && chess::isMate(after));
            seen.push_back({"mateIn" + std::to_string(moves), found});
            if (moves == 1 && (mated || judged.best) && onBackRank(before, mated ? played : *judged.best)) seen.push_back({"backRankMate", found});
            continue;
        }
        const auto themesOf = [&](const chess::Move& move) {
            std::vector<std::string> themes;
            const Motifs motifs = motifsOf(before, move);
            if (motifs.fork()) themes.push_back("fork");
            if (motifs.pinned >= 0) themes.push_back("pin");
            if (motifs.skewered >= 0) themes.push_back("skewer");
            if (motifs.uncovered >= 0) themes.push_back("discoveredAttack");
            if (winsPiece(record, ply, move)) themes.push_back("hangingPiece");
            if (move.promotion != PieceType::Empty) themes.push_back("promotion");
            return themes;
        };
        // Un bon coup montre ce qu'on sait faire ; une erreur, ce que le meilleur coup aurait fait de plus.
        const std::vector<std::string> done = themesOf(played);
        if (!isError(judged.quality)) {
            for (const std::string& theme : done) seen.push_back({theme, true});
            if (judged.quality == Quality::Brilliant) seen.push_back({"sacrifice", true});
        } else if (missed && judged.best) {
            for (const std::string& theme : themesOf(*judged.best)) if (std::find(done.begin(), done.end(), theme) == done.end()) seen.push_back({theme, false});
            if (isSacrifice(before, *judged.best)) seen.push_back({"sacrifice", false});
        }
    }
    // Une finale se juge en entier : tenue sans erreur, ou non.
    for (const Ending& ending : {pawns, rooks}) if (ending.moves >= 3) seen.push_back({ending.theme, ending.clean});
    return seen;
}

void learnFrom(App& app, const FinishedGame& game, const GameRecord& record, const Verdict& verdict) {
    if (!counts(game)) return;
    app.skills.addBrilliant(verdict.sides[static_cast<int>(game.human)].count[static_cast<std::size_t>(Quality::Brilliant)]);
    for (const auto& [theme, found] : themesIn(record, verdict, game.human)) app.settings.noteTheme(theme, found);
    app.settings.save();
}

void Skills::load(const std::string& directory) {
    directory_ = directory;
    std::ifstream file(directory + "/competences.txt");
    bool current = false;
    for (std::string line; std::getline(file, line);) {
        const std::vector<std::string> f = splitFields(line);
        if (f.size() == 2 && f[0] == "version") current = f[1] == "2";
        if (current && f.size() == 2 && f[0] == "partie") last_ = std::max(0, std::atoi(f[1].c_str())), fresh_ = false;
        if (f.size() != 4) continue;
        const int skill = std::atoi(f[1].c_str());
        if (f[0] != "competence" || skill < 0 || skill >= SkillCount) continue;
        // L'ancien compte mêlait les problèmes aux parties : on relit l'historique. Seuls les coups brillants n'y sont pas.
        if (!current && skill != SkillSacrifice) continue;
        games_[static_cast<std::size_t>(skill)] = std::max(0, std::atoi(f[2].c_str()));
        if (current) known_[static_cast<std::size_t>(skill)] = std::clamp(std::atoi(f[3].c_str()), 0, 5);
    }
}

void Skills::save() const {
    std::ostringstream all;
    all << "version\t" << 2 << "\npartie\t" << last_ << '\n';
    for (int i = 0; i < SkillCount; ++i) all << "competence\t" << i << '\t' << total(i) << '\t' << known_[static_cast<std::size_t>(i)] << '\n';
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
            if (!counts(game)) continue;
            try {
                const GameRecord record = recordOf(game);
                const SkillTally tally = skillsIn(record, game.human);
                for (std::size_t i = 0; i < tally.size(); ++i) games_[i] += tally[i];
                games_[SkillEndgame] += game.points() == 2 && remaining(record.last()).all <= 4;
            } catch (const std::exception&) {
                // Une ligne abîmée n'empêche pas de compter les autres.
            }
        }
    }
    const auto precise = std::count_if(all.begin(), all.end(), [](const FinishedGame& game) { return counts(game) && game.mine() >= PreciseGame; });
    changed = changed || games_[SkillPrecision] != precise;
    games_[SkillPrecision] = static_cast<int>(precise);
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
