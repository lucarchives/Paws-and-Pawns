#pragma once

#include <SDL.h>

#include <vector>

constexpr SDL_Color rgb(unsigned value) {
    return {static_cast<Uint8>(value >> 16), static_cast<Uint8>(value >> 8), static_cast<Uint8>(value), 255};
}

// Les couleurs d'origine des dessins (assets/dessins.txt) : chaque robe les remplace par les siennes.
namespace ink {
constexpr SDL_Color Night = rgb(0x2a1540), Cream = rgb(0xfff4e2), Red = rgb(0xff5233), Pink = rgb(0xffb3cb), Amber = rgb(0xffb23e),
                    Stripe = rgb(0x4a3472), Lilac = rgb(0xb7a2e6), Milk = rgb(0xfff0e0), Mauve = rgb(0xa793d6);
}

// Une robe de chat, qui donne ses couleurs à toute l'application.
struct Theme {
    const char* key;
    const char* name;
    SDL_Color light, dark;            // cases
    SDL_Color last;                   // case du dernier coup
    SDL_Color back, onBack;           // fond et texte posé dessus
    SDL_Color cat, stripe, ear, eye;  // le chat ; son museau a la couleur de l'oreille
    SDL_Color jaw, teeth;             // la bouche et le mot écrit dedans
    SDL_Color stage, foe;             // derrière un chat en scène ; derrière celui d'en face
    SDL_Color card, text;             // tuile et son texte
    SDL_Color other;                  // tuile alternée
    SDL_Color accent, onAccent;       // choix du curseur
    SDL_Color deep, onDeep, soft;     // panneau sombre, son texte, son texte secondaire ; et la fourrure des pièces noires
    SDL_Color raised, raisedToo;      // touches posées sur le panneau sombre
    SDL_Color action, onAction;       // bouton qui engage
    SDL_Color muted;                  // texte secondaire d'une tuile
};

inline const std::vector<Theme>& themes() {
    using namespace ink;
    // Une robe unie : un chat foncé sur un fond clair de sa couleur, et une seconde couleur pour le choix et les yeux.
    struct Coat { unsigned light, dark, last, back, cat, stripe, stage, foe, card, other, accent, raised, raisedToo, action; };
    const auto coat = [](const char* key, const char* name, const Coat& c) {
        const SDL_Color b = rgb(c.back), k = rgb(c.cat), a = rgb(c.accent);
        return Theme{key, name, rgb(c.light), rgb(c.dark), rgb(c.last), b, k, k, rgb(c.stripe), b, a, b, k, rgb(c.stage), rgb(c.foe), rgb(c.card), k,
                     rgb(c.other), a, k, k, Cream, b, rgb(c.raised), rgb(c.raisedToo), rgb(c.action), Cream, k};
    };
    static const std::vector<Theme> list = {
        {"chesshire", "Chesshire", Milk, Lilac, rgb(0xffd58a), Red, Night, Night, Stripe, Pink, Amber, Red, Cream, Pink, rgb(0x8f7cc4), Cream, Night, Pink,
         Amber, Night, Night, Cream, Pink, rgb(0x46306a), rgb(0x3a2455), Red, Cream, Night},
        {"clair", "Clair", rgb(0xfffaf2), rgb(0xf7bccd), rgb(0xffdc8c), Cream, Night, Night, Stripe, Pink, Amber, Red, Cream, rgb(0xd9ccf7), Lilac,
         rgb(0xffd9e3), Night, rgb(0xffe0bd), Amber, Night, rgb(0x57459a), Cream, rgb(0xffd3df), rgb(0x6a57ad), rgb(0x6150a3), Red, Cream, Night},
        // Fond noir absolu : sur l'écran OLED, ces pixels sont éteints.
        {"oled", "OLED", rgb(0xe6daf5), rgb(0x9a82d6), rgb(0xffc56b), rgb(0x000000), Cream, Red, rgb(0xd43c1e), rgb(0x000000), Cream, rgb(0x000000), Cream,
         rgb(0x7656c0), rgb(0x4a2f7a), rgb(0x24143a), Cream, rgb(0x35204f), Amber, Night, rgb(0x170b26), Cream, Pink, rgb(0x35204f), rgb(0x24143a),
         Red, Cream, rgb(0xd9c9e8)},
        coat("emeraude", "Émeraude", {0xf0f8e4, 0x8fce9c, 0xe6f08a, 0x9fd8a8, 0x0d4a3a, 0x1d6350, 0x6cc08a, 0x5fb98a, 0xf4fbe8, 0xd2efb4, 0xdcf25e, 0x1b5e4b, 0x155242, 0xe8502f}),
        coat("noyer", "Noyer", {0xfdeed6, 0xe0b27c, 0xffe27a, 0xe9c08a, 0x5a2e1c, 0x74432d, 0xc3cc92, 0xc39a6c, 0xfff4e2, 0xf6dcb0, 0xff9d4d, 0x74432d, 0x673823, 0xc23d22}),
        coat("ocean", "Océan", {0xeaf6fc, 0x92c8ec, 0xffe48a, 0xa8d8f0, 0x12366b, 0x255088, 0x72bdec, 0x62aade, 0xf0f9ff, 0xbdeeea, 0xffd84d, 0x255088, 0x1a4279, 0xf0563c}),
        coat("amethyste", "Améthyste", {0xf5edff, 0xc4aaef, 0xffe49a, 0xd3bdf5, 0x4b2a86, 0x6340a3, 0xecb8ee, 0xa98ae6, 0xfaf3ff, 0xf5d2f2, 0x93edc8, 0x6340a3, 0x563494, 0xd93a7c}),
        coat("graphite", "Graphite", {0xf4f4f6, 0xb9bbc7, 0xf0e78e, 0xd8d8de, 0x2e2f36, 0x474952, 0x8f95a8, 0x989cab, 0xf6f6f8, 0xc3c6d2, 0xf4e55c, 0x474952, 0x3a3c44, 0xd9432b}),
        {"minuit", "Minuit", rgb(0xe9e9ff), rgb(0x8f95e0), rgb(0xffd58a), rgb(0x16163a), Cream, rgb(0xff6fa5), rgb(0xe0578d), rgb(0x16163a), Cream, rgb(0x16163a), Cream,
         rgb(0x6a70d6), rgb(0x3b3b85), rgb(0x2b2b66), Cream, rgb(0x3b3b85), rgb(0xffd166), rgb(0x16163a), rgb(0x0b0b24), Cream, rgb(0xffb3cb),
         rgb(0x2b2b66), rgb(0x20204f), rgb(0xff6fa5), rgb(0x16163a), rgb(0xcfcff5)},
    };
    return list;
}

struct BoardStyle {
    const char* key;
    const char* name;
    SDL_Color light, dark;
    bool textured;  // image assets/images/boards/<key>.png
};

// Le premier suit les couleurs du thème.
inline const std::vector<BoardStyle>& boardStyles() {
    static const std::vector<BoardStyle> list = {
        {"theme", "Du thème", {}, {}, false},
        {"bois", "Bois", {216, 176, 122, 255}, {130, 80, 50, 255}, true},
        {"marbre", "Marbre", {238, 238, 234, 255}, {92, 112, 106, 255}, true},
        {"feutre", "Feutre", {214, 224, 196, 255}, {52, 108, 78, 255}, true},
        {"acier", "Acier", {190, 198, 208, 255}, {88, 98, 112, 255}, true},
        {"nuit", "Nuit étoilée", {92, 102, 162, 255}, {28, 28, 66, 255}, true},
        {"tournoi", "Tournoi", {238, 238, 210, 255}, {118, 150, 86, 255}, false},
        {"glacier", "Glacier", {236, 244, 250, 255}, {128, 172, 200, 255}, false},
        {"corail", "Corail", {252, 232, 222, 255}, {226, 128, 112, 255}, false},
        {"lavande", "Lavande", {240, 234, 250, 255}, {160, 136, 204, 255}, false},
        {"sable", "Sable", {246, 236, 212, 255}, {208, 174, 122, 255}, false},
        {"encre", "Encre", {226, 228, 232, 255}, {70, 78, 92, 255}, false},
    };
    return list;
}

struct PieceSet {
    const char* key;  // dossier assets/images/pieces/<key> ; sauf les trois premiers, tracés de assets/dessins.txt
    const char* name;
};
// Tracés d'un jeu dessiné : « piece/ » pour les chats, « souris/ » ; vide si ce sont des images.
inline std::string drawnPieces(const std::string& set, bool white) {
    if (set == "chats" || (set == "duel" && white)) return "piece/";
    return set == "souris" || set == "duel" ? "souris/" : "";
}
inline const std::vector<PieceSet>& pieceSets() {
    static const std::vector<PieceSet> list = {
        {"chats", "Chats"}, {"duel", "Chat et souris"}, {"souris", "Souris"}, {"classique", "Classique"}, {"bois", "Bois"}, {"metal", "Or et acier"}, {"verre", "Cristal"},
        {"neon", "Néon"}, {"bonbon", "Bonbon"}, {"encre", "Encre"}, {"pixel", "Pixel"},
        {"minimal", "Minimal"}, {"jetons", "Jetons"},
    };
    return list;
}

// Texte rouge, vert ou or : assombri sur fond clair pour rester lisible.
inline SDL_Color inkOf(const Theme& theme, SDL_Color color);

constexpr SDL_Color Danger = rgb(0xe2432a);
constexpr SDL_Color Good = rgb(0x2fae7a);
constexpr SDL_Color Gold = rgb(0xffb23e);

inline SDL_Color mix(SDL_Color a, SDL_Color b, float k) {
    const auto part = [k](Uint8 x, Uint8 y) { return static_cast<Uint8>(x + (y - x) * k); };
    return {part(a.r, b.r), part(a.g, b.g), part(a.b, b.b), 255};
}

inline SDL_Color inkOf(const Theme& theme, SDL_Color color) {
    return theme.card.r > 128 ? mix(color, {0, 0, 0, 255}, 0.38F) : color;
}

// Une tuile non choisie, à peine détachée du fond : un chat crème ou nuit s'y voit.
inline SDL_Color restOf(const Theme& theme) {
    return theme.back.r * 3 + theme.back.g * 6 + theme.back.b < 500 ? theme.card : mix(theme.back, theme.cat, 0.16F);
}

inline SDL_Color withAlpha(SDL_Color color, Uint8 alpha) {
    color.a = alpha;
    return color;
}
