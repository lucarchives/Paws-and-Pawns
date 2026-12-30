// Finales à conclure : les positions sont contrôlées par Stockfish dans tests/core_tests.cpp.
#include "endgames.hpp"

#include <algorithm>
#include <cstdlib>

const std::vector<Endgame>& endgames() {
    static const std::vector<Endgame> list = {
        {"deux-tours", "Deux tours", "Facile", "mate", "RR K", "Une tour barre une rangée, l'autre donne échec sur la suivante : l'escalier. Si le roi s'approche, éloignez la tour de l'autre côté.", {}},
        {"dame", "Roi et dame", "Facile", "mate", "KQ K", "Réduisez la cage du roi avec la dame, sans donner d'échecs inutiles. Puis approchez votre roi. Attention au pat !", {}},
        {"tour", "Roi et tour", "Moyen", "mate", "KR K", "La tour coupe l'échiquier. Quand les deux rois se font face, un échec de la tour repousse l'autre d'une rangée.", {}},
        {"pion", "Roi et pion", "Moyen", "promotion with 500cp", "KP K", "Le roi passe devant, le pion suit. Prenez l'opposition : face à l'autre roi, une case entre les deux, à lui de jouer.",
         {"8/8/4k3/8/4K3/8/4P3/8 w - - 0 1", "8/3k4/8/3K4/8/3P4/8/8 w - - 0 1", "3k4/8/3K4/8/3P4/8/8/8 w - - 0 1"}},
        {"nulle", "Arrêter un pion", "Moyen", "draw in 12", "K KP", "Restez devant le pion. Quand le roi adverse avance, placez-vous en face de lui.",
         {"4k3/8/8/4K3/4P3/8/8/8 b - - 0 1", "8/3k4/8/3KP3/8/8/8/8 b - - 0 1", "8/8/2k5/8/2KP4/8/8/8 b - - 0 1"}},
        {"dame-pion", "Dame contre pion", "Difficile", "mate", "KQ KP", "Donnez des échecs qui forcent le roi à se mettre devant son pion. À ce moment-là, votre roi gagne un pas.",
         {"6K1/8/8/8/8/1Q6/3pk3/8 w - - 0 1", "7K/8/8/8/8/4Q3/1p6/1k6 w - - 0 1"}},
        {"lucena", "Gagner avec une tour", "Difficile", "promotion with 300cp", "KRP KR", "La position de Lucena : montez la tour sur la quatrième rangée, sortez le roi, puis bloquez les échecs avec la tour.",
         {"1K6/1P2k3/8/8/8/8/r7/3R4 w - - 0 1", "6K1/3k2P1/8/8/8/8/7r/4R3 w - - 0 1", "3K4/3P1k2/8/8/8/8/2r5/6R1 w - - 0 1"}},
        {"philidor", "Tenir avec une tour", "Difficile", "draw in 15", "KR KRP", "La défense de Philidor : la tour garde la sixième rangée. Dès que le pion y arrive, filez tout en bas donner des échecs.",
         {"4k3/R7/8/3KP3/8/8/8/1r6 b - - 0 1", "3k4/7R/8/3KP3/8/8/8/r7 b - - 0 1"}},
    };
    return list;
}

const Endgame* endgameNamed(const std::string& key) {
    for (const Endgame& one : endgames()) if (key == one.key) return &one;
    return nullptr;
}

chess::Position endgameStart(const Endgame& endgame, std::mt19937& random, const std::string& avoid) {
    const auto differs = [&](const chess::Position& position) { return chess::positionKey(position) != avoid; };
    if (!endgame.starts.empty()) {
        const std::size_t count = endgame.starts.size(), first = random() % count;
        for (std::size_t i = 0; i < count; ++i) {
            const chess::Position position = chess::positionFromFen(endgame.starts[(first + i) % count]);
            if (differs(position)) return position;
        }
        return chess::positionFromFen(endgame.starts.front());
    }
    // Le roi adverse près du centre, les pièces du joueur n'importe où hors de sa portée.
    const std::string own = std::string(endgame.pieces).substr(0, std::string(endgame.pieces).find(' '));
    while (true) {
        chess::Position position;
        const int king = 8 * (3 + static_cast<int>(random() % 2)) + 2 + static_cast<int>(random() % 4);
        position.squares[king] = {chess::PieceType::King, chess::Color::Black};
        const auto place = [&](chess::PieceType type) {
            int square;
            do square = static_cast<int>(random() % 64);
            while (position.squares[square].type != chess::PieceType::Empty || std::max(std::abs(square % 8 - king % 8), std::abs(square / 8 - king / 8)) < 2);
            position.squares[square] = {type, chess::Color::White};
        };
        if (own.find('K') == std::string::npos) place(chess::PieceType::King);
        for (const char piece : own) place(piece == 'K' ? chess::PieceType::King : piece == 'Q' ? chess::PieceType::Queen : chess::PieceType::Rook);
        if (!chess::isInCheck(position, chess::Color::Black) && differs(position)) return position;
    }
}
