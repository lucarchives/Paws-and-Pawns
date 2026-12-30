#include "review.hpp"
#include "lang.hpp"

#include "motifs.hpp"
#include "openings.hpp"
#include "strong_engine.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using chess::Color;
using chess::Move;
using chess::PieceType;
using chess::Position;

namespace {

int signOf(Color color) { return color == Color::White ? 1 : -1; }

// Matériel que le joueur au trait peut gagner tout de suite, et le coup qui le gagne.
int bestCapture(const Position& position, Move* best = nullptr, bool piecesOnly = false) {
    int top = 0;
    for (const Move& move : chess::legalMoves(position)) {
        if (!chess::isCapture(position, move)) continue;
        if (piecesOnly && position.squares[move.to].type <= PieceType::Pawn) continue;
        const int gain = chess::exchangeValue(position, move);
        if (gain > top) {
            top = gain;
            if (best != nullptr) *best = move;
        }
    }
    return top;
}

// Le coup laisse-t-il volontairement une pièce à prendre, sans compensation matérielle immédiate ?
bool isSacrifice(const Position& before, const Move& move) {
    if (move.promotion != PieceType::Empty) return false;
    const PieceType captured = before.squares[move.to].type;
    const int gained = captured == PieceType::Empty ? 0 : chess::pieceValue(captured);
    Position after = before;
    chess::Undo undo;
    chess::makeMove(after, move, undo);
    Move taking;
    const int lost = bestCapture(after, &taking, true);
    if (lost - gained < 110) return false;
    if (taking.to == move.to) return true;
    // Autre pièce : elle ne devait pas être déjà perdue avant le coup.
    Position passed = before;
    passed.sideToMove = after.sideToMove;
    passed.enPassantSquare = -1;
    return !chess::isInCheck(before, before.sideToMove) && bestCapture(passed, nullptr, true) < 180;
}

int phaseOf(const Position& position, std::size_t ply) {
    int officers = 0;
    for (const chess::Piece& piece : position.squares) {
        if (piece.type >= PieceType::Knight && piece.type <= PieceType::Queen) ++officers;
    }
    if (officers <= 6) return 2;
    return ply < 20 && officers >= 12 ? 0 : 1;
}

double mean(const std::vector<double>& values) {
    double sum = 0, inverse = 0;
    for (double value : values) {
        sum += value;
        inverse += 1 / std::max(1.0, value);
    }
    // La moyenne harmonique fait peser les grosses erreurs.
    return values.empty() ? -1 : (sum / values.size() + values.size() / inverse) / 2;
}

}  // namespace

const QualityInfo& qualityInfo(Quality quality) {
    static const QualityInfo list[QualityCount] = {
        {"brillant", "Brillants", "{0} est brillant", 18, 165, 148},
        {"tres-bon", "Très bons", "{0} est un très bon coup", 63, 124, 240},
        {"meilleur", "Meilleurs", "{0} est le meilleur coup", 79, 168, 61},
        {"excellent", "Excellents", "{0} est excellent", 108, 179, 63},
        {"bon", "Bons", "{0} est un bon coup", 125, 156, 99},
        {"theorie", "Théorie", "{0} est un coup de théorie", 154, 106, 72},
        {"imprecision", "Imprécisions", "{0} est une imprécision", 232, 163, 12},
        {"erreur", "Erreurs", "{0} est une erreur", 238, 122, 26},
        {"manque", "Coups manqués", "{0} est une occasion manquée", 221, 74, 74},
        {"gaffe", "Gaffes", "{0} est une gaffe", 197, 32, 58},
        {"force", "Forcés", "{0} était le seul coup légal", 143, 124, 196},
    };
    return list[static_cast<int>(quality)];
}

double winChance(int score) {
    if (chess::isMate(score)) return score > 0 ? 100 : 0;
    return 100 / (1 + std::exp(-0.00368208 * score));
}

std::string scoreText(int score) {
    if (std::abs(score) == chess::MateScore) return "#";
    if (chess::isMate(score)) return "M" + std::to_string(std::abs(chess::mateIn(score)));
    return decimal(score / 100.0, true);
}

GameReview::GameReview(const GameRecord& record, const OpeningBook& book, long nodes)
    : record_(record), book_(book), nodes_(nodes), evaluations_(record.size() + 1) {
    worker_ = std::thread([this] { work(); });
}

GameReview::~GameReview() {
    stop_ = true;
    if (worker_.joinable()) worker_.join();
}

float GameReview::progress() const {
    return static_cast<float>(done_) / static_cast<float>(record_.size() + 1);
}

void GameReview::work() {
    for (std::size_t ply = 0; ply < evaluations_.size() && !stop_; ++ply) {
        evaluations_[ply] = evaluate(record_, ply, nodes_, 2500, 2, &stop_);
        ++done_;
    }
}

Evaluation evaluate(const GameRecord& record, std::size_t ply, long nodes, int milliseconds, int lines,
                    const std::atomic<bool>* stop) {
    const Position& position = record.at(ply);
    Evaluation result;
    const int sign = signOf(position.sideToMove);
    const std::vector<Move> legal = chess::legalMoves(position);
    if (legal.empty()) {
        result.score = chess::isInCheck(position, position.sideToMove) ? -sign * chess::MateScore : 0;
        return result;
    }
    if (chess::isInsufficientMaterial(position)) return result;
    strong::Request request;
    request.start = record.at(0);
    request.moves.assign(record.moves().begin(), record.moves().begin() + static_cast<std::ptrdiff_t>(ply));
    request.nodes = nodes;
    request.milliseconds = milliseconds;
    // « Très bon » exige de savoir si le deuxième coup était nettement moins bon : au moins deux lignes.
    request.lines = lines;
    result.lines = strong::analyse(request, stop);
    if (result.lines.empty()) return result;
    result.score = sign * result.lines[0].score;
    result.best = result.lines[0].move;
    if (result.lines.size() > 1) {
        result.second = result.lines[1].score;
        result.hasSecond = true;
    }
    return result;
}

bool GameReview::ready() {
    if (finished_) return true;
    if (done_ < record_.size() + 1) return false;
    worker_.join();
    verdict_ = judge(record_, book_, std::move(evaluations_));
    finished_ = true;
    return true;
}

namespace {

std::vector<Move> lineOf(const Evaluation& evaluation) {
    if (!evaluation.lines.empty() && !evaluation.lines[0].line.empty()) return evaluation.lines[0].line;
    return evaluation.best ? std::vector<Move>{*evaluation.best} : std::vector<Move>{};
}

std::string shown(const Position& position, const Move& move) {
    const std::string san = chess::toSan(position, move);
    return plainLetters ? san : localSan(san);
}

// Ce que le meilleur coup gagnait, et que l'on n'a pas pris.
std::string missed(const Position& before, const Move& best, const std::vector<Move>& line) {
    if (chess::isCapture(before, best) && chess::exchangeValue(before, best) >= 180) {
        const PieceType target = before.squares[best.to].type;
        return say("On pouvait gagner {0} en {1}.", {withArticle(target == PieceType::Empty ? PieceType::Pawn : target), chess::squareName(best.to)});
    }
    const Haul haul = haulOf(before, line, before.sideToMove);
    return haul.gain >= 90 ? say("Avec {0}, on gagnait {1}.", {haul.moves, haul.what}) : std::string{};
}

std::string chances(int had, int mover) {
    return say("Les chances de gain passent de {0} à {1}.", {percent(static_cast<int>(std::lround(winChance(had)))), percent(static_cast<int>(std::lround(winChance(mover))))});
}

// Aucun motif précis : ce que devient la position.
const char* keeps(int mover) { return mover >= 150 ? "Garde l'avantage." : mover > -100 ? "Garde une position équilibrée." : mover > -220 ? "Reste un peu en retrait, sans rien perdre." : "Résiste au mieux dans une position difficile."; }

std::string comment(const GameRecord& record, const Verdict& verdict, const std::string& opening, std::size_t index) {
    const ReviewedMove& move = verdict.moves[index];
    const Position& before = record.at(index);
    const Position& after = record.at(index + 1);
    const Move& played = record.moves()[index];
    const int sign = signOf(before.sideToMove);
    const int mover = sign * move.after, had = sign * move.before;
    const std::vector<Move> replies = lineOf(verdict.evaluations[index + 1]);
    if (record.sans()[index].back() == '#') return "Échec et mat !";
    const bool taking = index > 0 && chess::isCapture(record.at(index - 1), record.moves()[index - 1]);
    const auto why = [&](std::size_t most) { return purpose(before, played, taking ? std::optional(record.moves()[index - 1]) : std::nullopt, most); };
    switch (move.quality) {
        case Quality::Theory: return sentences({opening.empty() ? tr("Coup connu des livres d'ouvertures.") : say("{0}.", {opening}), why(opening.empty() || opening.size() > 30 ? 1 : 2)});
        case Quality::Forced: return sentences({"Il n'y avait pas d'autre choix.", why(1)});
        case Quality::Brilliant: {
            Move capture;
            bestCapture(after, &capture, true);
            const std::string piece = capture.to >= 0 ? withArticle(after.squares[capture.to].type) : "du matériel";
            const std::string then = chess::isMate(mover) && mover > 0 ? say("Le mat est en vue, en {0}.", {std::to_string(chess::mateIn(mover))}) : why(1);
            return sentences({say("Offre {0}, et la position le justifie.", {piece}), then});
        }
        case Quality::Great: return sentences({had > 150 ? "Le seul coup qui garde tout l'avantage." : "Le seul coup qui tient vraiment la position.", why(1)});
        case Quality::Best:
        case Quality::Excellent:
        case Quality::Good: {
            if (chess::isMate(mover) && mover > 0) return sentences({say("Le mat est en vue, en {0}.", {std::to_string(chess::mateIn(mover))}), why(1)});
            if (chess::isMate(mover)) return sentences({say("Permet un mat en {0}.", {std::to_string(-chess::mateIn(mover))}), why(1)});
            const std::string reason = why(2);
            return reason.empty() ? tr(keeps(mover)) : reason;
        }
        default: break;
    }
    // Erreurs : dire ce que la réponse adverse gagne, ce qui a été manqué, et ce que la position y perd.
    if (chess::isMate(had) && had > 0 && !(chess::isMate(mover) && mover > 0)) {
        return sentences({say("Un mat en {0} était possible.", {std::to_string(chess::mateIn(had))}), move.best ? say("Il commençait par {0}.", {shown(before, *move.best)}) : std::string{}});
    }
    if (chess::isMate(mover) && mover < 0) {
        return sentences({say("Permet un mat en {0}.", {std::to_string(-chess::mateIn(mover))}), replies.empty() ? std::string{} : say("L'adversaire commence par {0}.", {shown(after, replies[0])})});
    }
    const std::string cost = harm(before, played, replies);
    const std::string chance = move.best ? missed(before, *move.best, lineOf(verdict.evaluations[index])) : std::string{};
    if (move.quality == Quality::Miss && !chance.empty()) return sentences({chance, chances(had, mover)});
    if (!cost.empty()) return sentences({cost, chances(had, mover)});
    return sentences({chance.empty() ? why(1) : chance, chances(had, mover)});
}

}  // namespace

Refutation refute(const Position& before, const Move& played, const Evaluation& evaluation) {
    Position after = before;
    chess::Undo undo;
    chess::makeMove(after, played, undo);
    const int mine = signOf(before.sideToMove) * evaluation.score;
    if (chess::legalMoves(after).empty()) return {{}, chess::isInCheck(after, after.sideToMove) ? "Échec et mat !" : "C'est pat : la partie serait nulle."};
    if (chess::isMate(mine) && mine < 0) return {evaluation.best, say("Permet un mat en {0}.", {std::to_string(-chess::mateIn(mine))})};
    // Une perte se montre, même si la position reste bonne ; un simple échange de menaces, seulement si elle devient mauvaise.
    const std::vector<Move> line = lineOf(evaluation);
    const std::string cost = harm(before, played, line, false);
    if (!cost.empty() && (mine <= -150 || haulOf(after, line, after.sideToMove).gain >= 180)) return {evaluation.best, cost};
    if (mine <= -150) return {evaluation.best, "L'adversaire prend l'avantage."};
    if (mine >= 150) return {{}, "Ce coup est bon, mais il y a encore mieux."};
    return {{}, "Ce coup ne perd rien, mais laisse passer l'occasion."};
}

Verdict judge(const GameRecord& record, const OpeningBook& book, std::vector<Evaluation> evaluations, const Verdict* earlier) {
    Verdict verdict;
    if (evaluations.empty()) return verdict;
    verdict.evaluations = std::move(evaluations);
    verdict.moves.resize(verdict.evaluations.size() - 1);
    std::vector<bool> theory;
    std::vector<std::string> openings;
    bool known = record.keyAt(0) == chess::positionKey(chess::initialPosition());
    for (std::size_t i = 0; i < verdict.moves.size(); ++i) {
        if (known) {
            const auto next = book.continuations(record.at(i));
            known = std::any_of(next.begin(), next.end(), [&](const Continuation& c) { return c.move == record.moves()[i]; });
        }
        theory.push_back(known);
        const Opening* opening = known ? book.find(record.at(i + 1)) : nullptr;
        openings.push_back(opening == nullptr ? std::string{} : openingName(opening->name));
    }
    std::vector<int> first;  // évaluations avant correction : ce qu'on pouvait voir sur le moment
    for (const Evaluation& evaluation : verdict.evaluations) first.push_back(evaluation.score);
    // La position suivante est analysée un coup plus loin : elle corrige la précédente. Le camp au
    // trait obtient au moins ce que donne le coup joué, et exactement cela si c'était le meilleur.
    for (std::size_t i = verdict.moves.size(); i-- > 0;) {
        Evaluation& here = verdict.evaluations[i];
        int next = verdict.evaluations[i + 1].score;
        if (chess::isMate(next)) next += next > 0 ? -1 : 1;  // un demi-coup de plus avant le mat
        const int sign = signOf(record.at(i).sideToMove);
        const bool best = here.best && *here.best == record.moves()[i];
        if (best || sign * next > sign * here.score) here.score = next;
    }
    std::vector<double> all[2], phases[2][3];
    for (std::size_t i = 0; i < verdict.moves.size(); ++i) {
        const Position& position = record.at(i);
        const Move& played = record.moves()[i];
        const Color color = position.sideToMove;
        const int sign = signOf(color);
        ReviewedMove& move = verdict.moves[i];
        move.before = verdict.evaluations[i].score;
        move.after = verdict.evaluations[i + 1].score;
        move.best = verdict.evaluations[i].best;
        const double before = winChance(sign * move.before), after = winChance(sign * move.after);
        const bool best = move.best && *move.best == played;
        const double seen = winChance(sign * first[i]);
        // La base d'ouvertures nomme aussi des pièges (mat du sot) : une gaffe, ou un mat, n'est pas de la théorie.
        if (before - after >= 20 || record.sans()[i].back() == '#') theory[i] = false;
        move.loss = best || theory[i] ? 0 : std::max(0.0, before - after);
        // Un petit écart entre deux analyses n'est souvent que du bruit : si la première comparait déjà
        // ce coup au meilleur, son écart à elle fait foi.
        if (move.loss > 5 && move.loss <= 10) {
            for (const chess::RootMove& line : verdict.evaluations[i].lines) {
                if (line.move == played) move.loss = std::min(move.loss, std::max(0.0, winChance(verdict.evaluations[i].lines.front().score) - winChance(line.score)));
            }
        }
        move.accuracy = std::clamp(103.1668 * std::exp(-0.04354 * move.loss) - 3.1669, 0.0, 100.0);

        const bool recapture = i > 0 && record.moves()[i - 1].to == played.to && chess::isCapture(record.at(i - 1), record.moves()[i - 1]);
        // L'adversaire venait de se tromper, et rien n'a été perdu : seulement l'occasion.
        const bool chance = i > 0 && isError(verdict.moves[i - 1].quality) && verdict.moves[i - 1].loss >= 10 && after >= 40;
        // Dans une position déjà gagnée, seul un sacrifice qui force le mat reste remarquable.
        const bool onlyMate = best && verdict.evaluations[i].hasSecond && chess::isMate(sign * first[i + 1]) && !chess::isMate(verdict.evaluations[i].second);
        const std::size_t choices = chess::legalMoves(position).size();
        if (theory[i]) move.quality = Quality::Theory;
        else if (choices == 1) move.quality = Quality::Forced;
        else if (record.sans()[i].back() == '#') move.quality = Quality::Best;
        else if (move.loss <= 2 && after >= 45 && (seen < 97 || onlyMate) && isSacrifice(position, played)) move.quality = Quality::Brilliant;
        else if (best && verdict.evaluations[i].hasSecond && !recapture && after >= 40 &&
                 seen - winChance(verdict.evaluations[i].second) >= 12) move.quality = Quality::Great;
        else if (best || move.loss < 0.3) move.quality = Quality::Best;
        else if (move.loss <= 2) move.quality = Quality::Excellent;
        else if (move.loss <= 5) move.quality = Quality::Good;
        else if (move.loss >= 10 && chance) move.quality = Quality::Miss;
        else if (move.loss <= 10) move.quality = Quality::Inaccuracy;
        else if (move.loss <= 20) move.quality = Quality::Mistake;
        else move.quality = Quality::Blunder;

        SideReview& side = verdict.sides[static_cast<int>(color)];
        ++side.count[static_cast<int>(move.quality)];
        all[static_cast<int>(color)].push_back(move.accuracy);
        phases[static_cast<int>(color)][phaseOf(position, i)].push_back(move.accuracy);
        const ReviewedMove* old = earlier != nullptr && i < earlier->moves.size() ? &earlier->moves[i] : nullptr;
        if (old != nullptr && old->quality == move.quality && old->before == move.before && old->after == move.after && old->best == move.best) {
            move.comment = old->comment, move.better = old->better;
            continue;
        }
        move.comment = comment(record, verdict, openings[i], i);
        if (move.best && !best && !theory[i] && choices > 1 && move.quality != Quality::Best) {
            const bool taking = i > 0 && chess::isCapture(record.at(i - 1), record.moves()[i - 1]);
            move.better = purpose(position, *move.best, taking ? std::optional(record.moves()[i - 1]) : std::nullopt, 1);
            if (move.comment.find(move.better) != std::string::npos) move.better.clear();  // la même raison ne se dit pas deux fois
        }
    }
    for (int c = 0; c < 2; ++c) {
        verdict.sides[c].accuracy = std::max(0.0, mean(all[c]));
        for (int p = 0; p < 3; ++p) verdict.sides[c].phase[p] = mean(phases[c][p]);
    }
    return verdict;
}
