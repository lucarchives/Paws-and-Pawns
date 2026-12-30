#pragma once

#include "app.hpp"
#include "game_record.hpp"

#include <optional>
#include <string>
#include <vector>

// Échiquier interactif : curseur, appui, glisser-déposer, promotion, animations.
class BoardView {
public:
    SDL_Rect rect{0, 0, 720, 720};
    bool flipped = false;
    int cursor = 12;
    int hint = -1;    // case mise en évidence par un indice
    int wrong = -1;   // case d'arrivée d'un coup refusé
    std::string badge;                  // jugement affiché sur le dernier coup
    std::optional<chess::Move> arrow;   // meilleur coup
    std::optional<chess::Move> threat;  // ce que l'adversaire menace
    std::vector<chess::Move> arrows;    // explications d'une leçon
    std::vector<int> marked;
    std::vector<int> attacked;          // pièces en danger
    bool mice = false;                  // les pions noirs sont des souris
    std::optional<bool> dots;           // coups possibles ; sinon, selon les réglages
    // Camp qui peut préparer ses coups pendant que l'autre réfléchit.
    std::optional<chess::Color> premover;

    // À appeler à chaque image : détecte les changements, anime et sonorise.
    void show(App& app, const GameRecord& record);
    // Coup légal choisi par le joueur au trait, si canMove.
    std::optional<chess::Move> update(App& app, const Input& input, bool canMove, bool keys = true);
    const std::vector<chess::Move>& premoves() const { return premoves_; }
    void clearPremoves();
    // Premier pré-coup s'il est légal dans position ; sinon tous sont oubliés.
    std::optional<chess::Move> takePremove(const chess::Position& position);
    // Annule une sélection, une promotion ou les pré-coups ; false s'il n'y avait rien à annuler.
    bool cancel();
    bool holding() const { return selected_ >= 0 || promotionTo_ >= 0; }  // une pièce attend sa case
    void draw(App& app, bool showCursor = true);
    bool turning = false;  // le plateau se tourne après chaque coup : attendre la fin de l'animation
    bool animating(const App& app) const;
    void reset() { key_.clear(), act_ = {}, facing_.reset(), alarmAt_ = calmAt_ = 0; }
    // Le coup est refusé : la pièce y va, secoue la tête et revient.
    void reject(App& app, const chess::Move& move);

private:
    // Une pièce en chemin ; ms = 0 : elle est déjà posée là par le doigt.
    struct Slide {
        chess::Piece piece;
        int from, to;
        int wait = 0, ms = 0;
        float high = 12;  // la hauteur du bond, pour une case de 90
    };
    // Le dernier coup, tant qu'il bouge.
    struct Act {
        std::vector<Slide> slides;
        chess::Piece taken;
        int takenAt = -1;
        bool promoted = false;
        chess::Color mover = chess::Color::White;
        Uint32 at = 0;
        int travel = 0;
    };
    struct Refusal {
        chess::Piece piece;
        int from = -1, to = -1;
        bool dropped = false;
        Uint32 at = 0;
    };
    struct Pose { float dx = 0, dy = 0, sx = 1, sy = 1, turn = 0, foot = 0.88F; };  // turn en radians, autour du pied
    void put(App& app, chess::Piece piece, const SDL_Rect& cell, const Pose& pose, Uint8 alpha = 255, bool scared = false) const;
    void hop(App& app, const Slide& slide, float u) const;
    void become(App& app, chess::Piece piece, const SDL_Rect& cell, float u) const;
    void claws(App& app, const SDL_Rect& cell, Signs signs, float drawn, float gone) const;
    void alarm(App& app, const SDL_Rect& cell, chess::Color side, float since, float calm) const;
    bool drawTurning(App& app, const chess::Position& shown);
    std::optional<chess::Move> choose(App& app, const Input& input, bool canMove, bool keys);
    int squareAt(int x, int y) const;
    SDL_Rect squareRect(int square) const;
    SDL_Rect promotionRect(int index) const;
    void select(int square);
    // Position affichée, pré-coups compris.
    chess::Position board() const;
    bool premoving() const { return premover && position_.sideToMove != *premover; }
    std::optional<chess::Move> attempt(int square);
    void slide(App& app, const chess::Position& before, const chess::Move& move, bool backwards);

    chess::Position position_;
    std::string key_;
    int lastFrom_ = -1, lastTo_ = -1;
    bool check_ = false;
    int selected_ = -1;
    std::vector<chess::Move> targets_;
    bool dragging_ = false, wasSelected_ = false, dropped_ = false;
    int pressedSquare_ = -1;
    int dragX_ = 0, dragY_ = 0;
    int promotionTo_ = -1, promotionFocus_ = 0;
    std::vector<chess::Move> premoves_;
    Act act_;
    Refusal refusal_;
    int king_ = -1;                      // celui qui est en échec
    bool mate_ = false;
    Uint32 alarmAt_ = 0, calmAt_ = 0;    // 0 : il l'était déjà, ou n'a jamais été en échec
    int calm_ = -1;
    int raised_ = -1;                    // la pièce choisie, depuis raisedAt_
    Uint32 raisedAt_ = 0, choiceAt_ = 0; // choiceAt_ : le choix d'une promotion s'est ouvert
    std::optional<bool> facing_;         // le côté qu'on voyait ; s'il change, le plateau tourne
    Uint32 facingAt_ = 0;
};
