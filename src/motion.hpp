#pragma once

#include <SDL.h>

#include <algorithm>
#include <map>
#include <string>

// Une attente dont on ne connaît l'avancement que par à-coups : ce qu'on en montre avance sans s'arrêter, au rythme déjà
// observé et sans jamais dépasser le palier suivant.
class Steady {
public:
    // done : la part vraiment faite, de 0 à 1 ; step : ce que vaut un palier.
    float follow(double done, double step, Uint32 now, bool still);
    float shown() const { return shown_; }

private:
    float shown_ = 0;
    double done_ = 0, pace_ = 900;  // millisecondes par palier
    Uint32 started_ = 0, stepped_ = 0, last_ = 0;
};

// Les petits mouvements de l'interface : une valeur rejoint sa cible, retrouvée d'une image à l'autre.
class Motion {
public:
    enum Cursor { Amber, Frame, CursorCount };

    bool still = false;  // tout s'affiche d'un coup : animations coupées, et contrôles
    void tick(Uint32 now, bool acted);  // acted : une touche ou un doigt vient d'agir
    void clear();   // une autre page est là : tout y commence en place
    void settle() { opened_ = now_; }  // la page n'est pas encore posée

    // Arrive vite et se pose.
    static float ease(float t) { const float u = 1 - std::clamp(t, 0.0F, 1.0F); return 1 - u * u * u; }

    // Rejoint target ; la première fois, y est déjà.
    float glide(const std::string& name, float target, int ms = 140);
    SDL_Rect glide(const std::string& name, const SDL_Rect& target, int ms = 140);
    // Le curseur part de sa place précédente, mais seulement après une action : une liste qui défile l'emporte avec elle.
    SDL_Rect follow(Cursor which, const SDL_Rect& target);
    // Ce que l'ambre en chemin couvre encore d'une autre tuile.
    bool crossing(const SDL_Rect& tile, SDL_Rect& part) const;
    float arrival(int ms) const { return still ? 1 : ease(static_cast<float>(now_ - opened_) / ms); }

    // Une bouche se ferme presque, change de mot et se rouvre. Renvoie son ouverture ; shown est ce qu'elle dit.
    template <class T> struct Turn { T shown{}; float open = 1; Uint32 frame = 0; };
    template <class T> float turn(Turn<T>& turn, const T& wanted) const {
        const bool fresh = still || turn.frame + 1 < frame_;
        turn.frame = frame_;
        if (fresh) turn.shown = wanted, turn.open = 1;
        else if (!(turn.shown == wanted)) {
            turn.open -= step_ / 80.0F;
            if (turn.open <= 0) turn.shown = wanted, turn.open = 0;
        } else turn.open = std::min(1.0F, turn.open + step_ / 150.0F);
        return turn.open * turn.open * (3 - 2 * turn.open);
    }

    Uint32 now() const { return now_; }
    // Vrai si ce qui suit n'était pas à l'image précédente : tout y est alors déjà en place.
    bool fresh(Uint32& frame) const {
        const bool gone = still || frame + 1 < frame_;
        frame = frame_;
        return gone;
    }

private:
    struct Value { float from = 0, to = 0; Uint32 at = 0, frame = 0; };
    struct Place { SDL_Rect target{}, shown{}; float x = 0, y = 0, w = 0, h = 0; Uint32 at = 0, frame = 0; };
    std::map<std::string, Value> values_;
    Place cursors_[CursorCount];
    Uint32 now_ = 0, opened_ = 0, frame_ = 10, step_ = 0;
    bool acted_ = false;
};
