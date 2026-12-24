#pragma once

#include "chess.hpp"
#include "drawings.hpp"
#include "texture_packs.hpp"
#include "theme.hpp"

#include <SDL.h>
#include <SDL_ttf.h>

#include <map>
#include <string>
#include <tuple>
#include <vector>

constexpr int ScreenWidth = 1280;
constexpr int ScreenHeight = 720;

enum class Align { Left, Center, Right };
// Onest pour les textes, Alumni Sans pour les titres. Un texte gras d'au moins 26 est un titre.
enum Face { Plain, Bold, Title };
// Sourire, bouche plate ou moue.
enum class Jaw { Grin, Flat, Pout };

// Primitives de dessin : aplats, tracés, texte vectoriel, pièces.
class Gfx {
public:
    bool initialize(const std::string& assetDirectory, bool hidden, std::string& error);
    void shutdown();
    // Plateau et pièces intégrés, puis fichiers du skin de la carte SD par-dessus.
    bool applySkin(const TexturePackManager& packs, const BoardStyle& board,
                   const std::string& pieces, std::string& error);

    void setTheme(const Theme& theme);
    const Theme& theme() const { return *theme_; }
    // Pour montrer un chat dans une autre robe, sans toucher au reste.
    void setCoat(const Theme& coat) { theme_ = &coat; }

    void begin();    // fond uni
    void present();
    bool screenshot(const std::string& path);

    void fill(const SDL_Rect& rect, SDL_Color color);
    void round(const SDL_Rect& rect, int radius, SDL_Color color);
    void circle(int x, int y, int radius, SDL_Color color);
    void line(float x0, float y0, float x1, float y1, float thickness, SDL_Color color);
    void arrow(float x0, float y0, float x1, float y1, float thickness, SDL_Color color);
    // Image de assets/images, chargée au premier usage.
    void image(const std::string& name, const SDL_Rect& rect, Uint8 alpha = 255);
    // Tracé de assets/dessins.txt. (x, y) : où tombe son origine ; scale : pixels par unité du dessin.
    // Un chat prend les couleurs de la robe, corrigées pour rester visible sur le fond donné.
    void draw(const std::string& name, float x, float y, float scale, Uint8 alpha = 255);
    void cat(const std::string& name, float x, float y, float scale, SDL_Color on);
    // Agrandi au mieux dans le rectangle, centré.
    void sign(const std::string& name, const SDL_Rect& rect, Uint8 alpha = 255);
    void tinted(const std::string& name, const SDL_Rect& rect, SDL_Color night, SDL_Color cream);
    const Drawing* drawing(const std::string& name) const { return drawings_.find(name); }
    // Une bouche, et le mot qui la remplit comme des dents.
    void mouth(const SDL_FRect& rect, Jaw jaw, SDL_Color color, float bend = 0.12F);
    void teeth(const std::string& word, const SDL_FRect& rect, Jaw jaw, SDL_Color color, float bend = 0.12F, float gum = 0.07F, float side = 0.09F);
    // Une dent entre deux abscisses de la bouche (de 0 à 1), à margin pixels des lèvres, coins arrondis.
    void tooth(const SDL_FRect& mouth, Jaw jaw, float bend, float from, float to, float margin, SDL_Color color);
    static std::pair<float, float> lipsAt(const SDL_FRect& mouth, Jaw jaw, float bend, float at);  // ordonnées des lèvres
    void clip(const SDL_Rect* rect);
    // Restreint encore la découpe en cours, et la remet telle quelle en sortant du bloc.
    struct Clipped {
        Clipped(Gfx& gfx, const SDL_Rect& rect);
        ~Clipped();
        Gfx& gfx;
        SDL_Rect before{};
        bool was = false;
    };
    // Tout ce qui suit (chats, bouches et mots) se dessine tête en bas autour de ce point, jusqu'à upright().
    void upsideDown(float x, float y) { turned_ = true; pivot_ = {x, y}; }
    void upright() { turned_ = false; }
    void mirror(bool on) { mirrored_ = on; }  // retourne les tracés suivants de gauche à droite
    void polygon(const std::vector<SDL_FPoint>& points, SDL_Color color);  // convexe
    void triangle(SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_Color color);

    // Renvoie la largeur dessinée. maxWidth > 0 : tronque avec "...".
    int text(const std::string& value, int x, int y, int size, SDL_Color color,
             Align align = Align::Left, int face = Plain, int maxWidth = 0);
    // y : milieu des capitales. Pour centrer un mot dans une tuile ou un bouton.
    int middle(const std::string& value, int x, int y, int size, SDL_Color color,
               Align align = Align::Left, int face = Title, int maxWidth = 0);
    // Un caractère ou deux, centrés sur leur dessin et non sur leur boîte : pour les boutons ronds.
    void glyph(const std::string& value, float x, float y, int size, SDL_Color color, int face = Bold);
    int textWidth(const std::string& value, int size, int face = Plain);
    // Texte sur plusieurs lignes ; renvoie la hauteur occupée.
    // maxHeight > 0 : réduit les caractères pour y tenir.
    int paragraph(const std::string& value, int x, int y, int width, int size, SDL_Color color, int maxHeight = 0, Align align = Align::Left, int face = Plain);
    int paragraphHeight(const std::string& value, int width, int size);
    void languageChanged();  // à appeler après setLanguage()

    // Contrôle des débordements dans les tests : textes et cartes dessinés pendant l'image.
    struct Drawn { SDL_Rect rect; std::string text; bool cut = false; };
    std::vector<Drawn>* audit = nullptr;

    void piece(chess::Piece piece, const SDL_Rect& rect, Uint8 alpha = 255, bool scared = false);
    bool cats() const { return cats_; }
    // Échiquier nu : skin actif ou couleurs du thème.
    void board(const SDL_Rect& rect);
    void board(const SDL_Rect& rect, const BoardStyle& style);  // aperçu d'un autre style
    SDL_Color lightSquare() const { return themed() ? theme_->light : style_->light; }
    SDL_Color darkSquare() const { return themed() ? theme_->dark : style_->dark; }

private:
    struct Label {
        SDL_Texture* texture = nullptr;
        int width = 0, height = 0, top = 0;
        float middleX = 0, middleY = 0;  // milieu du dessin, seulement pour glyph()
        Uint32 lastUsed = 0;
    };
    bool themed() const { return style_ == nullptr || style_ == &boardStyles().front(); }
    struct Sprite {
        SDL_Texture* texture = nullptr;
        float width = 0, height = 0;   // en unités logiques
        Uint32 lastUsed = 0;
    };
    void draw(const std::string& name, float x, float y, float scale, const std::vector<std::pair<SDL_Color, SDL_Color>>& swap, const std::string& key, Uint8 alpha);
    void clearSprites();
    void squares(const SDL_Rect& rect, SDL_Color light, SDL_Color dark);
    // Police 0 : celles de l'application. Les suivantes, celles de la console, pour les autres écritures.
    struct Source { const void* data = nullptr; std::size_t size = 0; std::string path; int kind = 0; };
    void findSystemFonts();
    TTF_Font* font(int size, int face, int source = 0);
    std::vector<std::pair<TTF_Font*, std::string>> runs(const std::string& value, int size, int face);
    int measure(const std::string& value, int size, int face);
    int write(const std::string& value, int x, int y, int size, SDL_Color color, Align align, int face, int maxWidth);
    int capMiddle(int size, int face);  // du haut du texte au milieu des capitales
    std::vector<std::string> wrap(const std::string& value, int width, int size, int face = Plain);
    void clearFonts();
    SDL_Surface* compose(const std::string& value, int size, int face, int& above);
    const Label& label(const std::string& value, int size, int face);
    SDL_Texture* loadImage(const std::string& path, int size, std::string& error);
    void clearLabels();
    void updateScale();

    const Theme* theme_ = &themes().front();
    std::string assets_;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* disc_ = nullptr;
    SDL_Texture* board_ = nullptr;
    SDL_Texture* pieces_[2][6]{};
    const BoardStyle* style_ = nullptr;
    void copy(SDL_Texture* texture, SDL_FRect target);
    bool turned_ = false, mirrored_ = false;
    SDL_FPoint pivot_{};
    bool cats_ = false;  // pièces tracées
    Drawings drawings_;
    std::map<std::string, Sprite> sprites_;
    std::map<std::string, SDL_Texture*> images_;
    float scale_ = 1.0F;
    std::map<std::tuple<int, int, int>, TTF_Font*> fonts_;
    std::map<std::pair<int, int>, int> caps_;
    std::vector<Source> systemFonts_;
    std::map<std::string, int> widths_;
    std::map<std::string, Label> labels_;
};
