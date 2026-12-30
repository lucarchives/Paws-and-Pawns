#pragma once

#include <SDL.h>

#include <map>
#include <string>
#include <vector>

// Les chats, les pièces et les signes : des tracés à plat (assets/dessins.txt), remplis à la définition de l'écran.
// Une ligne « # nom x0 y0 x1 y1 suite », puis des couches :
//   F couleur opacité tracé            S couleur opacité épaisseur bouts-ronds tracé
//   C ±tracé|±tracé   découpe (seul : plus de découpe)        E ±tracé   découpe à trous
struct Drawing {
    struct Point { float x, y; };
    using Outline = std::vector<std::vector<Point>>;  // courbes déjà en segments
    struct Layer {
        char kind = 'F';
        SDL_Color color{};
        float width = 0;
        bool round = false;
        Outline outline;
        std::vector<std::vector<int>> knots;  // où finit chaque commande, dans les points de outline
    };
    float x = 0, y = 0, w = 0, h = 0;
    std::string rest;
    std::vector<Layer> layers;
};

class Drawings {
public:
    bool load(const std::string& path, std::string& error);
    const Drawing* find(const std::string& name) const;

private:
    std::map<std::string, Drawing> list_;
};

// Remplissage lissé d'un contour : une valeur de 0 à 1 par pixel.
std::vector<float> coverage(const Drawing::Outline& outline, int width, int height, bool holes = false);
// Le contour d'un trait, à remplir ou à réunir avec une forme tournant dans le même sens.
Drawing::Outline stroke(const Drawing::Outline& source, float width, bool round);
// Le dessin à l'échelle demandée ; swap remplace des couleurs entières par d'autres.
SDL_Surface* rasterize(const Drawing& drawing, float scale, const std::vector<std::pair<SDL_Color, SDL_Color>>& swap);
