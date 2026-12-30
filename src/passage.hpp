#pragma once

#include <SDL.h>

#include <string>
#include <vector>

class App;

// Ce qu'une page montre du chat de l'application ; relevé pendant draw().
struct Pose {
    bool home = false;     // le grand chat du menu
    bool column = false;   // la colonne de gauche des autres pages
    bool glasses = false;  // ses lunettes, pour les leçons
    std::string worn;      // ce que le grand chat porte d'autre
    SDL_FRect mouth{};
    std::vector<int> cuts;  // coupures entre deux rangées qui se touchent
};

// Le passage d'une page à l'autre. Vers ou depuis le menu, le chat avale les rangées, change de carrure et sort les suivantes.
// Entre deux autres pages il cligne sans bouger, et les rangées se remplacent en glissant à peine.
class Passage {
public:
    bool running() const { return running_; }
    void stop() { running_ = false; }
    void leave(App& app);              // la page affichée va partir : on en garde l'image
    void enter(bool back);             // une autre a pris sa place ; back : on revient en arrière
    void arrived(App& app);            // la nouvelle page vient d'être dessinée à part
    void draw(App& app, Uint32 now);

private:
    using Rows = std::vector<SDL_Rect>;
    static Rows rows(App& app, const Pose& pose, int from);
    void large(App& app, float t);
    void light(App& app, float t);
    void slide(App& app, float t) const;
    void body(App& app, float t, float left, float right, float shape) const;
    void glasses(App& app, float t, float left) const;
    void eyes(App& app, float t, float left, float right, float shape, float lid, bool late) const;
    void words(App& app, bool late, float left, float right, float off) const;
    void mouth(App& app, float t, float left, float right, float shape, bool late) const;

    Pose old_, now_;
    Rows oldRows_, newRows_, oldAll_, newAll_;
    bool running_ = false, back_ = false, first_ = false;
    float age_ = 0;  // en millisecondes
    Uint32 last_ = 0;
};
