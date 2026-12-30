#pragma once

#include "screens.hpp"
#include "widgets.hpp"

// Les rangées de réglages : leur dessin et leurs gestes.
namespace setting {

enum Row { Effects = 1, Letters, Coordinates, LegalMoves, Tongue, Music = 8, Animations };
constexpr int Notch = 100;  // crans des jauges : 101 à 110, puis 201 à 210
constexpr int Step = 62, Height = 57;
// Hauteur d'une ligne ; à la verticale, une jauge a sa propre ligne, entre un moins et un plus.
inline int heightOf(Row row) { return !tall() ? Height : row == Effects || row == Music ? 112 : 68; }

void draw(App& app, Row row, const SDL_Rect& rect, const Focus& focus);
// Gauche et droite règlent le volume de la ligne ; A passe au suivant, puis revient à zéro.
// Renvoie ce qui a été choisi en dehors de ces rangées, ou -1.
int update(App& app, Focus& focus, const Input& input);

void line(App& app, const SDL_Rect& rect, int id, bool focused, const std::string& label, const std::string& detail, const std::string& value, bool on = false);
// Une robe : son chat sur son fond. L'active est entourée d'ambre ; le curseur, d'un cadre double.
void coat(App& app, const Theme& coat, const SDL_Rect& rect, int id, bool focused);
void wear(App& app, const Theme& coat);
void mark(App& app, const SDL_Rect& rect, int id, bool focused, bool active);

}  // namespace setting
