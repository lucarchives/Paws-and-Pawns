#pragma once

#include "practice.hpp"

#include <random>
#include <string>
#include <vector>

// Une finale à jouer jusqu'au bout contre Stockfish.
struct Endgame {
    const char* key;  // dans la progression enregistrée
    const char* name;
    const char* level;
    const char* goal;    // voir parseGoal()
    const char* pieces;  // celles du joueur, un espace, celles de l'adversaire
    const char* method;
    std::vector<const char*> starts;  // positions FEN ; vide : tirées au sort avec ces pièces
};
const std::vector<Endgame>& endgames();
const Endgame* endgameNamed(const std::string& key);
// Une position de départ, différente de avoid quand c'est possible.
chess::Position endgameStart(const Endgame& endgame, std::mt19937& random, const std::string& avoid = {});
