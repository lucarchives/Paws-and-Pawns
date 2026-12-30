#pragma once

#include "app.hpp"

#include <optional>
#include <string>
#include <utility>
#include <vector>

// Dans un navigateur, il n'y a ni manette ni lettres de touches : tout se touche. À la verticale, l'écran mesure
// 560 unités de large, 393 points sur un iPhone : les 44 points d'un bouton font 63 unités.
constexpr int TouchSize = 63;

// Panneau à droite de l'échiquier ; à la verticale, sa scène passe au-dessus et le reste en dessous.
inline SDL_Rect SidePanel{720, 0, 560, 720};
// Écrans de choix : le chat à gauche, le contenu à droite. À la verticale, le chat devient un bandeau, et title(), column()
// et tabs() repoussent le contenu à mesure qu'ils se dessinent.
inline SDL_Rect Content{424, 100, 830, 558};
inline int PanelLeft = 748, PanelRight = 1252, PanelWidth = 504;
inline int KeysTop = 632;  // barre de touches au bas du panneau

struct Place {
    SDL_Rect board{0, 0, 720, 720};
    int stage = 0;    // hauteur de la scène, au-dessus de l'échiquier
    int keys = 632;   // haut de la barre du bas
};
inline Place place;
void arrange();  // au début de chaque image, d'après la taille de l'écran

// La scène d'un panneau, haute de height en largeur. below() place ensuite la suite sous l'échiquier.
SDL_Rect sceneOf(int height);
// Où l'écran répond à un geste impossible : sur les touches, jamais sur un chat ; footer() et keys() le donnent.
inline SDL_Rect noticeSpot{};
constexpr int NoticeHeight = 58;
void below(App& app, int from);
// À la verticale : la hauteur voulue sous l'échiquier, prise sur la scène dans la limite du possible.
void share(int lower);
// Le bandeau du chat. Avant column() : la hauteur que demande la page dessous, et celle à garder sous le texte.
// Après : la colonne du texte, et l'ordonnée où il s'arrête.
struct Band { int wanted = 0, under = 0, left = 0, low = 0; };
inline Band band;
inline bool shallow() { return tall() && place.stage - SafeTop < 160; }  // une scène basse : le bouton de retour y prend la gauche
inline bool tight(int from) { return tall() && KeysTop - from < 256; }  // un onglet de navigateur, avec ses barres

void stroke(App& app, const std::vector<SDL_FPoint>& points, float thickness, SDL_Color color);
void chevron(App& app, float x, float y, float size, SDL_Color color, bool left = false);
// Le dessin d'une action, d'après son nom français ; false s'il n'en existe pas.
bool icon(App& app, const std::string& name, float x, float y, float size, SDL_Color ink);
// En haut à gauche : une flèche ronde, ou un bouton qui dit où il mène. dark : sur une page sombre.
// Renvoie son bord droit.
int backButton(App& app, const std::string& word = {}, bool dark = false, Action action = Action::Back);
int besideButton(App& app, const std::string& word);  // où écrire dans la scène : à droite du bouton si elle est basse
int backTop();              // son ordonnée

using Hint = std::pair<Action, std::string>;
// Ce qu'il reste des rappels de touches quand chaque chose se touche directement.
std::vector<Hint> bare(const std::vector<Hint>& items);

// Une grande tuile de l'accueil : un titre, une ou deux lignes, et son chat coupé net au bas à droite.
struct BigTile {
    SDL_Rect rect;
    SDL_Color ground;
    std::string title, text, cat;
    std::string due = {};      // ce qui attend, en petit
    bool column = false;       // haute et étroite : le chat sous le titre
    int room = 0;              // largeur laissée au texte, quand la tuile porte un autre dessin
};
void bigTile(App& app, const BigTile& tile, int id);

// Une page plus haute que l'écran, au doigt : elle continue un peu sur sa lancée.
struct Flick {
    SDL_Rect view{};
    float offset = 0, speed = 0;
    int lit = 0;  // la barre ne se montre que pendant le défilement
    void update(const Input& input, int height);  // height : tout le contenu
    void bar(App& app, int height) const;
};
// Une page qui défile sous son titre : tout ce qui se dessine entre begin() et end() y est coupé, boutons compris.
struct Sheet : Flick {
    int height = 0;
    int begin(App& app, int foot = 0);  // foot : ce que garde le bas de l'écran ; renvoie la première ordonnée
    void end(App& app, int bottom);     // bottom : la dernière
    void update(const Input& input) { Flick::update(input, height); }
};
SDL_Rect cornerTag();      // en haut à droite, à côté du titre
// Une zone tactile, coupée au cadre visible.
void clippedZone(App& app, const SDL_Rect& rect, const SDL_Rect& view, int id);
// Le grand bouton du bas, sur toute la largeur, jusqu'au bord de l'écran.
void bottomButton(App& app, const std::string& label, int id, bool able = true);
int bottomButtonTop();
