#pragma once

#include "chess.hpp"

#include <optional>
#include <string>

// Le jeu des souris : une pièce blanche joue seule et attrape tout ce qui traîne.
// « Ra1 d4 d7 » : une tour en a1, des souris (pions noirs) en d4 et d7. Aucun roi sur le plateau.
chess::Position huntStart(const std::string& hunt);
int miceLeft(const chess::Position& position);

struct HuntPlan {
    int moves = 0;  // le minimum
    chess::Move first;
};
std::optional<HuntPlan> solveHunt(const chess::Position& position);  // rien : une souris ne peut plus être prise
