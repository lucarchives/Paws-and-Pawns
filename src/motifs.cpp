#include "motifs.hpp"

#include "ai.hpp"
#include "lang.hpp"
#include "live_review.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>

using chess::Color;
using chess::Move;
using chess::Piece;
using chess::PieceType;
using chess::Position;

namespace {

constexpr int Minor = 280;  // à partir du cavalier

const Piece& at(const Position& position, int square) { return position.squares[static_cast<std::size_t>(square)]; }
Color other(Color side) { return side == Color::White ? Color::Black : Color::White; }

int value(const Position& position, int square) {
    const PieceType type = at(position, square).type;
    return type == PieceType::King ? 10000 : type == PieceType::Empty ? 0 : chess::pieceValue(type);
}

Position played(Position position, const Move& move) {
    chess::Undo undo;
    chess::makeMove(position, move, undo);
    return position;
}

// La première case occupée dans cette direction, ou -1.
int along(const Position& position, int from, int file, int rank) {
    int x = from % 8 + file, y = from / 8 + rank;
    for (; x >= 0 && x < 8 && y >= 0 && y < 8; x += file, y += rank) {
        if (at(position, y * 8 + x).type != PieceType::Empty) return y * 8 + x;
    }
    return -1;
}

bool slides(PieceType type, int file, int rank) {
    return type == PieceType::Queen || (type == PieceType::Rook && (file == 0 || rank == 0)) || (type == PieceType::Bishop && file != 0 && rank != 0);
}

// Deux pièces adverses en ligne devant une pièce à longue portée.
struct Line {
    int near = -1, far = -1;
    bool operator==(const Line& line) const { return near == line.near && far == line.far; }
};
std::vector<Line> linesFrom(const Position& position, int square, Color side) {
    std::vector<Line> lines;
    const PieceType type = at(position, square).type;
    for (int file = -1; file <= 1; ++file) {
        for (int rank = -1; rank <= 1; ++rank) {
            if ((file == 0 && rank == 0) || !slides(type, file, rank)) continue;
            const int near = along(position, square, file, rank);
            if (near < 0 || at(position, near).color == side) continue;
            const int far = along(position, near, file, rank);
            if (far >= 0 && at(position, far).color != side) lines.push_back({near, far});
        }
    }
    return lines;
}

// from attaque-t-elle square à elle seule ? Les autres pièces de son camp ne font que barrer la route.
bool attacks(Position position, int from, int square) {
    const Color side = at(position, from).color;
    for (int i = 0; i < 64; ++i) {
        if (i != from && at(position, i).color == side) position.squares[static_cast<std::size_t>(i)].color = other(side);
    }
    return chess::isSquareAttacked(position, square, side);
}

int kingOf(const Position& position, Color side) {
    int king = 0;
    while (king < 63 && !(at(position, king).type == PieceType::King && at(position, king).color == side)) ++king;
    return king;
}

// Le camp au trait peut-il mater tout de suite ?
bool matesNow(const Position& position) {
    for (const Move& move : chess::legalMoves(position)) {
        const Position after = played(position, move);
        if (chess::isInCheck(after, after.sideToMove) && chess::legalMoves(after).empty()) return true;
    }
    return false;
}

int officers(const Position& position) {
    return static_cast<int>(std::count_if(position.squares.begin(), position.squares.end(), [](const Piece& piece) { return piece.type >= PieceType::Knight && piece.type <= PieceType::Queen; }));
}

int material(const Position& position, Color side) {
    int sum = 0;
    for (const Piece& piece : position.squares) {
        if (piece.type != PieceType::Empty && piece.type != PieceType::King) sum += (piece.color == side ? 1 : -1) * chess::pieceValue(piece.type);
    }
    return sum;
}

// Le rang, compté depuis son propre camp : 0 pour la première rangée.
int rankFor(Color side, int square) { return side == Color::White ? square / 8 : 7 - square / 8; }

bool isPassed(const Position& position, int square, Color side) {
    for (int i = 0; i < 64; ++i) {
        if (at(position, i).type == PieceType::Pawn && at(position, i).color != side && std::abs(i % 8 - square % 8) <= 1 && rankFor(side, i) > rankFor(side, square)) return false;
    }
    return true;
}

bool central(int square) { return square % 8 >= 3 && square % 8 <= 4 && square / 8 >= 3 && square / 8 <= 4; }
int fromCentre(int square) { return std::max(std::abs(2 * (square % 8) - 7), std::abs(2 * (square / 8) - 7)); }

// Les cases où une pièce peut aller, sans compter à qui est le trait.
int reach(const Position& position, int square) {
    Position view = position.sideToMove == at(position, square).color ? position : passed(position);
    std::vector<Move> moves;
    chess::pseudoLegalMoves(view, moves);
    return static_cast<int>(std::count_if(moves.begin(), moves.end(), [&](const Move& move) { return move.from == square; }));
}

std::string shown(const Position& position, const Move& move) {
    const std::string san = chess::toSan(position, move);
    return plainLetters ? san : localSan(san);
}

// La première lettre en minuscule : la phrase vient après deux points.
std::string lowered(std::string text) {
    if (text.empty()) return text;
    const auto a = static_cast<unsigned char>(text[0]), b = static_cast<unsigned char>(text.size() > 1 ? text[1] : 0);
    if (a >= 'A' && a <= 'Z') text[0] = static_cast<char>(a + 32);
    else if (a == 0xC3 && b >= 0x80 && b <= 0x9E) text[1] = static_cast<char>(b + 32);
    else if (a == 0xD0 && b >= 0x90 && b <= 0x9F) text[1] = static_cast<char>(b + 32);
    else if (a == 0xD0 && b >= 0xA0 && b <= 0xAF) text[0] = static_cast<char>(0xD1), text[1] = static_cast<char>(b - 32);
    return text;
}

}  // namespace

const char* withArticle(PieceType type) {
    switch (type) {
        case PieceType::Pawn: return "un pion";
        case PieceType::Knight: return "un cavalier";
        case PieceType::Bishop: return "un fou";
        case PieceType::Rook: return "une tour";
        case PieceType::Queen: return "la dame";
        default: return "une pièce";
    }
}

std::string sentences(const std::vector<std::string>& parts) {
    std::string all;
    for (const std::string& part : parts) {
        const std::string text = tr(part);
        if (text.empty()) continue;
        const bool wide = all.size() >= 3 && all.compare(all.size() - 3, 3, "。") == 0;
        if (!all.empty() && !wide) all += ' ';
        all += text;
    }
    return all;
}

Motifs motifsOf(const Position& before, const Move& move) {
    Motifs found;
    const Color side = before.sideToMove;
    const Position after = played(before, move);
    const std::vector<Move> replies = chess::legalMoves(after);
    found.safe = std::none_of(replies.begin(), replies.end(), [&](const Move& reply) { return reply.to == move.to && chess::exchangeValue(after, reply) > 0; });
    const Position view = passed(after);
    const int king = kingOf(after, other(side));
    const auto threatened = [&](int from) {
        std::vector<int> targets;
        for (const Move& next : chess::legalMovesFrom(view, from)) {
            if (value(view, next.to) < Minor || at(view, next.to).color == side) continue;
            if (std::find(targets.begin(), targets.end(), next.to) != targets.end()) continue;
            if (chess::exchangeValue(view, next) >= 150) targets.push_back(next.to);
        }
        if (attacks(after, from, king)) targets.push_back(king);
        return targets;
    };
    found.targets = threatened(move.to);
    if (found.safe) {
        const std::vector<Line> old = linesFrom(before, move.from, side);
        for (const Line& line : linesFrom(after, move.to, side)) {
            if (std::find(old.begin(), old.end(), line) != old.end()) continue;
            const int near = value(after, line.near), far = value(after, line.far);
            if (near >= Minor && far > near + 150) found.pinned = line.near;
            if (near > value(after, move.to) + 150 && far >= Minor && far < near) found.skewered = line.near;
        }
    }
    // Une autre pièce attaque par la case que l'on vient de quitter.
    for (int file = -1; file <= 1; ++file) {
        for (int rank = -1; rank <= 1; ++rank) {
            if (file == 0 && rank == 0) continue;
            const int behind = along(after, move.from, -file, -rank), target = along(after, move.from, file, rank);
            if (behind < 0 || target < 0 || behind == move.to || target == move.to) continue;
            const Piece piece = at(after, behind);
            if (piece.color != side || !slides(piece.type, file, rank) || at(after, target).color == side) continue;
            const std::vector<int> targets = threatened(behind);
            if (std::find(targets.begin(), targets.end(), target) != targets.end()) found.uncovered = target;
        }
    }
    return found;
}

std::string purpose(const Position& before, const Move& move, const std::optional<Move>& previous, std::size_t most) {
    std::vector<std::string> parts;
    const auto add = [&](const std::string& part) { if (parts.size() < most) parts.push_back(part); };
    const Color side = before.sideToMove, foe = other(side);
    const Piece piece = at(before, move.from);
    const Position after = played(before, move);
    const bool castles = chess::castlingOf(before, move).kingTo >= 0, capture = !castles && chess::isCapture(before, move);
    const bool wasInCheck = chess::isInCheck(before, side), check = chess::isInCheck(after, foe);
    if (check && chess::legalMoves(after).empty()) return tr("Échec et mat !");

    if (castles) add("Met le roi à l'abri et fait entrer la tour en jeu.");
    if (move.promotion != PieceType::Empty) add("Le pion arrive au bout et devient une pièce forte.");
    if (capture) {
        const PieceType taken = at(before, move.to).type == PieceType::Empty ? PieceType::Pawn : at(before, move.to).type;
        const int gain = chess::exchangeValue(before, move);
        const bool back = previous && previous->to == move.to;
        if (back) add("Reprend la pièce qui vient d'être prise.");
        else if (gain >= 90) add(say(material(before, side) + chess::pieceValue(taken) <= 50 ? "Récupère {0}." : "Gagne {0}.", {tr(withArticle(taken))}));
        else if (gain > -60 && taken != PieceType::Pawn) {
            add(say("Échange {0} contre {1}.", {tr(withArticle(piece.type)), tr(withArticle(taken))}));
            if (material(before, side) >= 200) add("Avec plus de pièces, chaque échange rapproche de la victoire.");
        }
    }
    const Motifs motifs = motifsOf(before, move);
    if (motifs.fork()) add(check ? "Fourchette : le roi et une autre pièce sont attaqués à la fois." : "Fourchette : deux pièces sont attaquées à la fois.");
    if (motifs.uncovered >= 0) add(at(after, motifs.uncovered).type == PieceType::King ? tr("Échec à la découverte : c'est la pièce de derrière qui attaque le roi.")
                                                                                          : say("S'écarte et laisse une autre pièce attaquer {0} en {1}.", {tr(withArticle(at(after, motifs.uncovered).type)), chess::squareName(motifs.uncovered)}));
    if (motifs.pinned >= 0) add(say("Cloue {0} en {1} : une pièce plus forte est juste derrière.", {tr(withArticle(at(after, motifs.pinned).type)), chess::squareName(motifs.pinned)}));
    if (motifs.skewered >= 0 && at(after, motifs.skewered).type != PieceType::King) add(say("Enfilade : la pièce en {0} doit fuir et laisse prendre celle de derrière.", {chess::squareName(motifs.skewered)}));
    if (wasInCheck) add("Sort de l'échec.");
    else if (!check && matesNow(passed(after))) add("Menace de faire mat au prochain coup.");
    if (check && !motifs.fork() && (motifs.uncovered < 0 || at(after, motifs.uncovered).type != PieceType::King)) add("Met le roi en échec.");
    if (!wasInCheck && !check && matesNow(passed(before)) && !matesNow(after)) add("Écarte une menace de mat.");

    // Les pièces en danger avant, qui ne le sont plus.
    if (!wasInCheck && !check && !castles) {
        const std::vector<int> old = attackedPieces(before, foe), now = attackedPieces(after, foe);
        const auto in = [](const std::vector<int>& list, int square) { return std::find(list.begin(), list.end(), square) != list.end(); };
        int saved = -1;
        for (const int square : old) {
            if (square != move.from && !in(now, square) && at(after, square).color == side && (saved < 0 || value(before, square) > value(before, saved))) saved = square;
        }
        if (in(old, move.from) && !in(now, move.to) && !capture) add(say("Met à l'abri {0}, en danger en {1}.", {tr(withArticle(piece.type)), chess::squareName(move.from)}));
        else if (saved >= 0) add(say("Protège {0} en {1}.", {tr(withArticle(at(before, saved).type)), chess::squareName(saved)}));
    }
    if (!check && motifs.safe && motifs.targets.size() == 1 && motifs.targets[0] != motifs.skewered && motifs.targets[0] != motifs.pinned) {
        add(say("Attaque {0} en {1}.", {tr(withArticle(at(after, motifs.targets[0]).type)), chess::squareName(motifs.targets[0])}));
    }
    // Un pion que rien ne garde, s'il n'y a pas mieux.
    if (!check && motifs.safe && motifs.targets.empty() && !castles) {
        const Position view = passed(after);
        for (const Move& next : chess::legalMovesFrom(view, move.to)) {
            if (at(view, next.to).type != PieceType::Pawn || attacks(before, move.from, next.to) || chess::exchangeValue(view, next) < 90) continue;
            add(say("Attaque {0} en {1}.", {tr(withArticle(PieceType::Pawn)), chess::squareName(next.to)}));
            break;
        }
    }
    if (parts.size() >= most || castles) return sentences(parts);

    // Le reste : placer ses pièces.
    const int left = officers(before), home = rankFor(side, move.from), rank = rankFor(side, move.to);
    const bool ending = left <= 6, light = piece.type == PieceType::Knight || piece.type == PieceType::Bishop;
    const auto at0 = [&](int file) { return side == Color::White ? file : 56 + file; };  // une case de la première rangée
    // Ce que la pièce surveille maintenant, et ne surveillait pas.
    const auto watches = [&](int square) { return attacks(after, move.to, square) && !attacks(before, move.from, square); };
    const int target = kingOf(after, foe);
    bool centre = false, support = false, aims = false;
    for (int square = 0; square < 64; ++square) {
        if (!watches(square)) continue;
        centre = centre || central(square);
        support = support || (central(square) && at(after, square).type == PieceType::Pawn && at(after, square).color == side);
        aims = aims || (fromCentre(target) >= 5 && std::max(std::abs(square % 8 - target % 8), std::abs(square / 8 - target / 8)) == 1);
    }
    if (light && home == 0 && rank > 0 && left >= 10) {
        add(say(centre ? "Développe {0}, qui surveille le centre." : "Développe {0} : une pièce de plus entre en jeu.", {tr(withArticle(piece.type))}));
        const int right = side == Color::White ? 1 : 4;
        const bool clear = at(after, at0(5)).type == PieceType::Empty && at(after, at0(6)).type == PieceType::Empty;
        if (!before.chess960 && (after.castlingRights & right) != 0 && clear && move.from % 8 >= 5) add("Ouvre la voie au roque.");
    } else if (light && rank >= 4 && motifs.safe && chess::isSquareAttacked(after, move.to, side)) {
        add(say("Installe {0} dans le camp adverse, sur une case bien tenue.", {tr(withArticle(piece.type))}));
    }
    if (piece.type == PieceType::Pawn) {
        if (rank >= 4 && move.promotion == PieceType::Empty && isPassed(after, move.to, side)) add("Avance un pion passé : aucun pion adverse ne peut plus l'arrêter.");
        else if (central(move.to) && !ending) add("Prend sa place au centre.");
        else if (support && !ending) add("Renforce le centre.");
        // Une pièce à longue portée respire derrière lui.
        for (int square = 0; square < 64 && !ending; ++square) {
            const Piece& behind = at(after, square);
            if (behind.color != side || behind.type != PieceType::Bishop || reach(after, square) < reach(before, square) + 2) continue;
            add(say("Libère {0}.", {tr(withArticle(behind.type))}));
            break;
        }
        // Une case où une pièce adverse pouvait venir s'installer.
        for (const Move& visit : chess::legalMoves(wasInCheck || check ? after : passed(before))) {
            const PieceType visitor = at(before, visit.from).type;
            if (wasInCheck || check || visit.from == move.to || !watches(visit.to) || rankFor(side, visit.to) > 4 || (visitor != PieceType::Knight && visitor != PieceType::Bishop) || at(before, visit.to).type != PieceType::Empty) continue;
            add(say("Empêche une pièce adverse de venir en {0}.", {chess::squareName(visit.to)}));
            break;
        }
        if (parts.empty() && rank >= 3 && !ending) add("Gagne de l'espace.");
    }
    if (piece.type == PieceType::Rook) {
        const auto pawns = [&](int file, bool mine) {
            int count = 0;
            for (int i = file; i < 64; i += 8) count += at(after, i).type == PieceType::Pawn && (!mine || at(after, i).color == side);
            return count;
        };
        if (rank == 6 && home != 6) add("Installe la tour sur l'avant-dernière rangée, où elle gêne le plus.");
        else if (move.to % 8 != move.from % 8 && pawns(move.to % 8, false) == 0) add("Place la tour sur une colonne ouverte, sans aucun pion.");
        else if (move.to % 8 != move.from % 8 && pawns(move.to % 8, true) == 0) add("Place la tour sur une colonne libre de ses propres pions.");
    }
    if (piece.type == PieceType::King && ending && !wasInCheck && fromCentre(move.to) < fromCentre(move.from)) add("Rapproche le roi du centre, où il est utile en finale.");
    if (aims && !check && motifs.safe && !capture && piece.type != PieceType::Pawn && piece.type != PieceType::King && !ending) add("Vise les cases autour du roi adverse.");
    // La dernière pièce qui séparait les deux tours s'en va.
    if (home == 0 && piece.type != PieceType::Rook && piece.type != PieceType::King && !ending) {
        std::vector<int> rooks;
        for (int file = 0; file < 8; ++file) if (at(after, at0(file)).type == PieceType::Rook && at(after, at0(file)).color == side) rooks.push_back(at0(file));
        if (rooks.size() == 2 && along(after, rooks[0], 1, 0) == rooks[1] && along(before, rooks[0], 1, 0) == move.from) add("Relie les deux tours.");
    }
    if (parts.empty() && piece.type != PieceType::Pawn && piece.type != PieceType::King && reach(after, move.to) >= reach(before, move.from) + 2) {
        add(say("Place {0} sur une case plus active.", {tr(withArticle(piece.type))}));
    }
    return sentences(parts);
}

Haul haulOf(Position position, const std::vector<Move>& line, Color side) {
    const std::size_t skipped = position.sideToMove == side ? 0 : 1;  // le coup de l'autre camp, déjà connu
    const Position start = position;
    const int before = material(position, side);
    std::vector<int> gains;
    std::vector<std::string> sans;
    std::vector<Position> after;
    std::size_t settled = 0;
    for (std::size_t i = 0; i < line.size() && i < 8 + skipped; ++i) {
        const std::vector<Move> legal = chess::legalMoves(position);
        if (std::find(legal.begin(), legal.end(), line[i]) == legal.end()) break;
        sans.push_back(shown(position, line[i]));
        position = played(position, line[i]);
        gains.push_back(material(position, side) - before);
        after.push_back(position);
        // Un compte n'est juste qu'une fois les prises finies.
        const bool known = i + 1 < line.size(), more = known && chess::isCapture(position, line[i + 1]);
        bool open = more;
        if (!known) for (const Move& next : chess::legalMoves(position)) open = open || (chess::isCapture(position, next) && chess::exchangeValue(position, next) >= 90);
        if (!open) settled = i + 1;
    }
    Haul haul;
    if (settled == 0) return haul;
    haul.gain = gains[settled - 1];
    if (haul.gain < 90) return haul;
    std::size_t last = 0;
    while (last + 1 < settled && (last < skipped || gains[last] < haul.gain)) ++last;
    for (std::size_t i = skipped; i <= std::min<std::size_t>(last, 4 + skipped); ++i) haul.moves += (i > skipped ? " " : "") + sans[i];
    // Ce qui manque à l'autre camp, et ce que cela a coûté.
    std::array<int, 7> lost{}, paid{};
    for (int i = 0; i < 64; ++i) {
        const Piece &old = at(start, i), &now = at(after[settled - 1], i);
        if (old.type != PieceType::Empty) ++(old.color == side ? paid : lost)[static_cast<std::size_t>(old.type)];
        if (now.type != PieceType::Empty) --(now.color == side ? paid : lost)[static_cast<std::size_t>(now.type)];
    }
    std::vector<PieceType> won, given;
    for (const PieceType type : {PieceType::Queen, PieceType::Rook, PieceType::Bishop, PieceType::Knight, PieceType::Pawn}) {
        const int net = lost[static_cast<std::size_t>(type)] - paid[static_cast<std::size_t>(type)];
        for (int n = 0; n < std::abs(net); ++n) (net > 0 ? won : given).push_back(type);
    }
    if (given.empty() && won.size() == 1) haul.what = withArticle(won[0]);
    else if (given.empty() && won.size() == 2 && won[0] == PieceType::Pawn) haul.what = "deux pions";
    else if (won.size() == 1 && given.size() == 1 && won[0] == PieceType::Rook && given[0] != PieceType::Pawn) haul.what = "une tour contre une pièce plus faible";
    else haul.what = "du matériel";
    return haul;
}

std::string harm(const Position& before, const Move& move, const std::vector<Move>& line, bool cited) {
    if (line.empty()) return {};
    const Position after = played(before, move);
    const Move& reply = line[0];
    const std::string answer = shown(after, reply);
    // Une pièce prise tout de suite, simple échange déduit : dire pourquoi elle est perdue.
    if (chess::isCapture(after, reply)) {
        const int paid = reply.to == move.to ? value(before, move.to) : 0;
        if (chess::exchangeValue(after, reply) - paid >= 180) {
            const PieceType lost = at(after, reply.to).type == PieceType::Empty ? PieceType::Pawn : at(after, reply.to).type;
            const std::vector<int> old = reply.to == move.to ? std::vector<int>{} : attackedPieces(before, after.sideToMove);
            const bool warned = std::find(old.begin(), old.end(), reply.to) != old.end();
            const std::vector<Move> back = chess::legalMoves(played(after, reply));
            const bool guarded = std::any_of(back.begin(), back.end(), [&](const Move& next) { return next.to == reply.to; });
            return sentences({say("Laisse {0} en prise en {1}.", {tr(withArticle(lost)), chess::squareName(reply.to)}),
                              warned ? "Cette pièce était déjà menacée : il fallait s'en occuper." : guarded ? value(after, reply.from) + 100 < value(after, reply.to) ? "Cette pièce est défendue, mais une moins forte peut la prendre." : "Cette pièce est plus attaquée que défendue."
                              : reply.to == move.to ? "L'adversaire gardait cette case." : "Rien ne défend cette pièce.",
                              cited ? say("L'adversaire joue {0}.", {answer}) : std::string{}});
        }
    }
    std::vector<std::string> parts;
    const Motifs motifs = motifsOf(after, reply);
    if (motifs.fork()) parts.push_back(say("Permet la fourchette {0}, qui attaque deux pièces à la fois.", {answer}));
    else if (motifs.uncovered >= 0) parts.push_back(say("Permet {0}, qui découvre une attaque en {1}.", {answer, chess::squareName(motifs.uncovered)}));
    else if (motifs.skewered >= 0) parts.push_back(say("Permet l'enfilade {0} : la pièce en {1} doit fuir et laisse prendre celle de derrière.", {answer, chess::squareName(motifs.skewered)}));
    else if (motifs.pinned >= 0) parts.push_back(say("Permet le clouage {0} : la pièce en {1} en protège une plus forte et ne peut plus bouger.", {answer, chess::squareName(motifs.pinned)}));
    std::vector<Move> whole{move};
    whole.insert(whole.end(), line.begin(), line.end());
    const Haul haul = haulOf(before, whole, after.sideToMove);
    if (haul.gain >= 90) parts.push_back(say("Après {0}, l'adversaire gagne {1}.", {haul.moves, tr(haul.what)}));
    const bool gives = chess::isCapture(after, reply) && !(chess::isCapture(before, move) && reply.to == move.to) && chess::exchangeValue(after, reply) <= -90;
    if (parts.empty() && gives) parts.push_back(say("L'adversaire peut offrir {0} avec {1}, et la position le justifie.", {tr(withArticle(at(after, reply.from).type)), answer}));
    // Reprendre après un échange n'apprend rien : dans ce cas, c'est l'échange lui-même qu'il faut nommer.
    if (parts.empty() && !(chess::isCapture(before, move) && reply.to == move.to)) {
        if (const std::string why = purpose(after, reply, chess::isCapture(before, move) ? std::optional(move) : std::nullopt, 1); !why.empty()) parts.push_back(say("L'adversaire répond {0} : {1}", {answer, lowered(why)}));
    }
    return sentences(parts);
}
