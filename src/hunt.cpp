#include "hunt.hpp"

#include "live_review.hpp"

#include <algorithm>
#include <deque>
#include <sstream>
#include <unordered_set>

namespace {

int squareOf(const std::string& name) { return name[0] - 'a' + (name[1] - '1') * 8; }

}  // namespace

chess::Position huntStart(const std::string& hunt) {
    chess::Position position;
    std::istringstream words(hunt);
    std::string word;
    words >> word;
    static const std::string letters = "PNBRQK";
    position.squares[static_cast<std::size_t>(squareOf(word.substr(1)))] = {static_cast<chess::PieceType>(letters.find(word[0]) + 1), chess::Color::White};
    while (words >> word) position.squares[static_cast<std::size_t>(squareOf(word))] = {chess::PieceType::Pawn, chess::Color::Black};
    return position;
}

int miceLeft(const chess::Position& position) {
    return static_cast<int>(std::count_if(position.squares.begin(), position.squares.end(), [](const chess::Piece& piece) {
        return piece.type != chess::PieceType::Empty && piece.color == chess::Color::Black;
    }));
}

std::optional<HuntPlan> solveHunt(const chess::Position& position) {
    struct Node {
        chess::Position position;
        HuntPlan plan;
    };
    std::deque<Node> queue{{position, {}}};
    std::unordered_set<std::string> seen{chess::positionKey(position)};
    while (!queue.empty()) {
        const Node node = std::move(queue.front());
        queue.pop_front();
        if (miceLeft(node.position) == 0) return node.plan;
        for (const chess::Move& move : chess::legalMoves(node.position)) {
            Node next = node;
            chess::Undo undo;
            chess::makeMove(next.position, move, undo);
            next.position = passed(next.position);
            if (!seen.insert(chess::positionKey(next.position)).second) continue;
            if (next.plan.moves++ == 0) next.plan.first = move;
            queue.push_back(std::move(next));
        }
    }
    return std::nullopt;
}
