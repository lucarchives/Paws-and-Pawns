#pragma once

#include "chess.hpp"

#include <optional>
#include <string>
#include <vector>

// Ce qu'un coup menace, une fois joué. Les cases valent -1 s'il n'y a rien.
struct Motifs {
    bool safe = false;         // la pièce jouée ne peut pas être prise à bon compte
    std::vector<int> targets;  // les pièces qu'elle attaque pour de bon, roi compris
    int pinned = -1;           // clouée devant une pièce qui vaut plus
    int skewered = -1;         // attaquée, avec une autre pièce derrière elle
    int uncovered = -1;        // attaquée par une pièce dont on vient d'ouvrir la ligne
    bool fork() const { return safe && targets.size() >= 2; }
};
Motifs motifsOf(const chess::Position& before, const chess::Move& move);

const char* withArticle(chess::PieceType type);  // « une tour », complément d'un verbe
std::string sentences(const std::vector<std::string>& parts);  // traduites, l'une à la suite de l'autre

// Ce que fait ce coup, en most phrases au plus, de la plus importante à la moins importante ; vide s'il n'a rien de particulier.
std::string purpose(const chess::Position& before, const chess::Move& move, const std::optional<chess::Move>& previous = {}, std::size_t most = 2);

// Ce que ce camp gagne pour de bon dans cette suite, et les coups qu'il y faut. Si elle commence par un coup de l'autre, ce coup compte sans être cité.
struct Haul {
    int gain = 0;
    std::string what, moves;
};
Haul haulOf(chess::Position position, const std::vector<chess::Move>& line, chess::Color side);

// Ce que coûte un coup : la réponse de l'adversaire, et ce qu'elle lui rapporte. line commence par cette réponse. Vide si l'on ne voit rien de précis.
// cited : faux quand la réponse est déjà écrite à côté.
std::string harm(const chess::Position& before, const chess::Move& played, const std::vector<chess::Move>& line, bool cited = true);
