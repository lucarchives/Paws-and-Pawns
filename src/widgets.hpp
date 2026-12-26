#pragma once

#include "lang.hpp"
#include "app.hpp"
#include "game_record.hpp"
#include "review.hpp"

#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>

// Panneau à droite de l'échiquier.
constexpr SDL_Rect SidePanel{720, 0, 560, 720};
// Écrans de choix : le chat à gauche, le contenu à droite.
constexpr SDL_Rect Content{424, 100, 830, 558};

// Focus générique sur les zones de l'écran : flèches, A ou doigt.
struct Focus {
    int id = 0;
    // Renvoie l'identifiant activé, ou -1.
    int update(App& app, const Input& input);
};

// Liste défilante au doigt et aux flèches.
struct ScrollList {
    SDL_Rect view{};
    int itemHeight = 64;
    int focus = 0;
    float offset = 0;

    int update(App& app, const Input& input, int count, bool keys = true);
    SDL_Rect item(int index) const;
    bool visible(int index) const;
    void reset() { focus = 0; offset = 0; }
    void ensureVisible(int count);
    void drawBar(App& app, int count, bool dark = false) const;  // dark : sur le bloc sombre
};

struct MoveList {
    SDL_Rect view{};
    float offset = 0;
    std::size_t lastView = static_cast<std::size_t>(-1);
    // Coup touché, exprimé en demi-coups joués.
    std::optional<std::size_t> update(App& app, const Input& input, const GameRecord& record);
    // badge : nom de l'image à afficher devant un coup, ou nullptr.
    std::function<const char*(std::size_t)> badge;
    void draw(App& app, const GameRecord& record);
};

// ---------- briques des écrans ----------

std::size_t letters(const std::string& text);  // et non octets
bool darkColor(SDL_Color color);
SDL_Color inkOn(const App& app, SDL_Color ground);  // le texte lisible sur cette couleur
// Une tuile à plat ; renvoie la couleur de son texte. Choisie, elle prend la couleur du curseur.
SDL_Color tile(App& app, const SDL_Rect& rect, SDL_Color color);
SDL_Color choice(App& app, const SDL_Rect& rect, bool focused, bool alternate = false);
void frame(App& app, const SDL_Rect& rect);  // cadre du curseur, quand la couleur dit déjà autre chose
void title(App& app, const std::string& text, int x = 26, int width = 800);
// Un nom centré sur y : sur une ligne, ou sur deux plus petites quand il est trop long.
int label(App& app, const std::string& text, int x, int y, int width, int size, SDL_Color color, int face = Plain);
void note(App& app, const std::string& text, int x, int y, int width = 0);  // petite ligne posée sur le fond
// Rangée d'onglets. Chacun est une zone : firstZone, firstZone + 1...
void tabs(App& app, const std::vector<std::string>& names, int active, const SDL_Rect& area, int size, int firstZone, Align align = Align::Left);
// Petit chiffre ou lettre dans un rond.
void key(App& app, const std::string& glyph, int x, int y, int radius, SDL_Color ground, SDL_Color ink);

// Un mot en capitales, accents compris.
std::string upper(const std::string& text);
Jaw jawOf(const std::string& name);
// Un chat (chat/, court/, bot/, noir/, blanc/) dont l'origine tombe en (x, y), et le mot qu'il dit.
struct Speech {
    std::string word;
    Jaw jaw = Jaw::Grin;
    float top = 204, height = 78;  // de la bouche, dans les unités du dessin
    float side = 0;                // marge autour du mot ; 0 : selon sa longueur
};
void talkingCat(App& app, const std::string& cat, float x, float y, float scale, SDL_Color on, const Speech& speech);
// Colonne de gauche des écrans de choix : le chat entier dit l'essentiel, deux lignes l'expliquent.
void column(App& app, const std::string& cat, const Speech& speech, const std::string& headline, const std::string& text);
// Scène au-dessus du panneau d'un plateau.
void stage(App& app, const SDL_Rect& rect, SDL_Color ground, const std::string& cat, const std::string& word, Jaw jaw = Jaw::Grin);
// Portrait sans nom, coupé aux bords du rectangle.
void avatar(App& app, const std::string& bot, const SDL_Rect& rect, SDL_Color ground);
// Portrait d'un adversaire sans dessin à lui : un des chats de l'application.
void plainCat(App& app, const std::string& cat, const SDL_Rect& rect, SDL_Color ground);
// Portrait avec le nom dans la bouche.
void namedCat(App& app, const std::string& bot, const std::string& name, const SDL_Rect& rect, SDL_Color ground, float top = -38);
// Un chat au milieu d'une tuile large, son mot dans la bouche.
void catTile(App& app, const SDL_Rect& rect, SDL_Color ground, const std::string& cat, const std::string& word, Jaw jaw = Jaw::Grin, const std::string& extra = {});
std::string shortName(const std::string& name);  // « Paul Morphy » : « Morphy »

// Trois chats qui grandissent. level : 1 à 3 ; aligné à droite sur x, centré sur y.
int difficulty(App& app, int level, int right, int y, int height, SDL_Color ink, SDL_Color ground, bool word = false);
// L'œil ouvert ou fermé sert d'interrupteur.
void eye(App& app, const SDL_Rect& rect, bool open, SDL_Color ink, SDL_Color ground);
// Petite bouche : 1 gagné, 0 nul, -1 perdu.
void result(App& app, const SDL_Rect& rect, int outcome);
void medal(App& app, const std::string& name, const SDL_Rect& rect);  // jugement d'un coup
// Une dent : le bas arrondi, ou le haut pour celles de la mâchoire du bas.
void fang(App& app, const SDL_Rect& rect, SDL_Color color, int radius, bool upward = false);
void progress(App& app, const SDL_Rect& rect, int done, int count, SDL_Color on, SDL_Color off);

// Bloc sombre du panneau, de y à la barre de touches ; renvoie la couleur de son texte.
constexpr int PanelLeft = SidePanel.x + 28, PanelRight = SidePanel.x + SidePanel.w - 28, PanelWidth = PanelRight - PanelLeft;
SDL_Color panel(App& app, int y);
// Grand bouton du bloc, avec sa lettre ; une zone tactile.
void goButton(App& app, int y, const std::string& label, int zone, const char* glyph = "A");
// Bandeau à deux lignes du bloc.
void strip(App& app, int y, const std::string& line1, const std::string& line2, SDL_Color ground);
// Bouton de la difficulté ou du tri, commandé par « − ».
void minusTag(App& app, const SDL_Rect& rect, const std::string& label, int level, SDL_Color ground);

// Panneau « Trier », commun aux leçons, aux ouvertures et aux exercices de Lichess.
struct SortPanel {
    bool open = false;
    int focus = 0;
    // true : l'action a été consommée par le panneau.
    bool update(App& app, const Input& input);
    void draw(App& app);
    static void tag(App& app, const SDL_Rect& rect, SDL_Color ground);  // le bouton qui l'ouvre
    // Rangs à afficher, dans l'ordre choisi ; level : 1 à 3.
    static std::vector<int> order(const App& app, std::vector<int> items, const std::function<int(int)>& level);
};
int levelOf(const char* name);  // « Facile », « Moyen » ou « Difficile »

void header(App& app, const std::string& title, const std::string& subtitle);
void button(App& app, const SDL_Rect& rect, const std::string& label, bool focused, bool primary = false);

// Choix de la couleur (0 Blancs, 1 Noirs, 2 au hasard).
void sideButton(App& app, const SDL_Rect& rect, int side, bool on, bool focused);

using Hint = std::pair<Action, std::string>;
const char* glyphOf(Action action);
// Rappel des commandes ; chaque élément est aussi un bouton tactile. L sans R vaut pour les deux.
void hints(App& app, const SDL_Rect& area, const std::vector<Hint>& items, SDL_Color ink);
void footer(App& app, const std::vector<Hint>& items, int x = 26, int width = 0);
// Barre de touches au bas du panneau d'un plateau. La première peut être mise en avant ; B est toujours rouge.
constexpr int KeysTop = 632;
void keys(App& app, const std::vector<Hint>& items, bool first = false);

struct PlayerInfo {
    chess::Color color = chess::Color::White;
    std::string name;
    std::string detail;
    std::string clock;
    std::string bot;  // clé du portrait, vide pour un humain
    bool active = false;
    bool hurry = false;  // presque plus de temps
};
// Un joueur en scène : son chat dit word, éveillé quand c'est à lui. Nom et précisions dans le coin.
void playerStage(App& app, const SDL_Rect& rect, const PlayerInfo& player, SDL_Color ground, const std::string& word);
void corner(App& app, int x, int y, const std::string& large, const std::string& small, SDL_Color ink, Align align = Align::Left, int width = 150);
void clockTag(App& app, const SDL_Rect& rect, const PlayerInfo& player);
// Pièces prises par side, et son avance matérielle.
void captures(App& app, int x, int y, int width, chess::Color side, const chess::Position& position);
void lastSeconds(App& app, long left, int& second);  // une bouchée par seconde, sous dix secondes
SDL_Color groundOf(const App& app, const std::string& bot);  // ambre, ou rose derrière un pelage roux
// Le jugement d'un coup : son chat, son mot, sa couleur.
void verdict(App& app, const SDL_Rect& rect, Quality quality);

// Une analyse en cours : une dent par dixième.
void waiting(App& app, const std::string& headline, double part);

// Fin de partie en grand.
struct Poster {
    std::string cat, word;
    Jaw jaw = Jaw::Grin;
    SDL_Color ground{};
    std::string left, leftText, right, rightText;
};
void poster(App& app, const Poster& poster, const std::vector<Hint>& items);

// Nom de la dernière ouverture répertoriée rencontrée jusqu'à la position affichée.
const Opening* openingOf(const App& app, const GameRecord& record);
std::string openingLabel(const App& app, const GameRecord& record);
// Barre d'évaluation sous la scène ; shown glisse vers target, en % de chances des Blancs.
void evalBar(App& app, int y, double& shown, double target);
std::string endText(const chess::GameStatus& status);
// L/R, ZL/ZR : parcourt la partie. true si l'action a été consommée.
bool browse(GameRecord& record, Action action);
std::string levelText(int rating);
