#include "board_view.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

constexpr int StepMs = 190, KnightMs = 270, PlainMs = 170;  // PlainMs : animations coupées, un simple glissement
constexpr Uint32 LandMs = 220, TurnMs = 620;
constexpr chess::PieceType promotions[4] = {
    chess::PieceType::Queen, chess::PieceType::Rook, chess::PieceType::Bishop, chess::PieceType::Knight};

// Les courbes des mouvements, de 0 à 1.
float part(float t, float from, float to) { return std::clamp((t - from) / (to - from), 0.0F, 1.0F); }
float smooth(float k) { k = std::clamp(k, 0.0F, 1.0F); return k * k * (3 - 2 * k); }
float fallIn(float k) { k = std::clamp(k, 0.0F, 1.0F); return k * k * k; }
float over(float k, float s = 1.7F) { k = std::clamp(k, 0.0F, 1.0F) - 1; return 1 + (s + 1) * k * k * k + s * k * k; }  // dépasse, puis se pose
float shiver(float t, float from, float length, float size, float speed) { return t < from || t > from + length ? 0 : std::sin((t - from) * speed * 6.2832F) * size * (1 - (t - from) / length); }
constexpr float Pi = 3.14159265F;

struct Key { float at, value; float (*curve)(float) = smooth; };
float along(float t, std::initializer_list<Key> keys) {
    const Key* before = keys.begin();
    if (t <= before->at) return before->value;
    for (const Key* next = before + 1; next != keys.end(); before = next++) {
        if (t < next->at) return before->value + (next->value - before->value) * next->curve((t - before->at) / (next->at - before->at));
    }
    return before->value;
}

void shadow(App& app, float x, float y, float wide, float high, float strength) {
    if (strength <= 0.01F) return;
    std::vector<SDL_FPoint> points;
    for (int i = 0; i < 24; ++i) points.push_back({x + wide * std::cos(Pi * i / 12), y + high * std::sin(Pi * i / 12)});
    app.gfx.polygon(points, withAlpha(ink::Night, static_cast<Uint8>(255 * strength)));
}

// Ce qu'on entend d'un coup : la pièce qui se pose à l'arrivée, puis ce que le coup a de particulier.
void sound(App& app, const std::string& san, int landing) {
    const auto has = [&](char c) { return san.find(c) != std::string::npos; };
    const bool cats = app.gfx.cats();
    const auto play = [&](const char* name, float gain, int delay = 0) { app.audio.play(name, gain, 1, landing + delay); };
    if (san.rfind("O-O", 0) == 0) play("roque", Quiet);
    else if (has('x')) play(cats ? "prise" : "mange", 0.45F);
    else if (!has('=')) play("pose", Quiet);
    if (san[0] == 'N' && landing > 0) app.audio.play("bond", 0.3F);
    if (has('=')) play(has('Q') ? "couronne" : has('R') ? "creneaux" : has('B') ? "entaille" : "cabriole", Telling);
    if (has('#')) play("tombe", 0.75F, app.motion.still ? 250 : 850);  // quand le roi touche le sol
    else if (has('+')) play(cats ? "echec" : "menace", Telling, 90);
}

}  // namespace

void BoardView::show(App& app, const GameRecord& record) {
    const std::size_t view = record.view();
    const std::string& key = record.keyAt(view);
    if (key == key_) return;
    act_ = {};
    refusal_ = {};
    const bool was = check_ && king_ >= 0;
    const int before = king_;
    bool forward = false;
    if (view > 0 && key_ == record.keyAt(view - 1)) {
        forward = true;
        slide(app, record.at(view - 1), record.moves()[view - 1], false);
        sound(app, record.sans()[view - 1], std::max(0, act_.travel - 20));
    } else if (view < record.size() && key_ == record.keyAt(view + 1)) {
        slide(app, record.at(view), record.moves()[view], true);
        app.audio.play("annule", Quiet);
    }
    dropped_ = false;
    key_ = key;
    // L'adversaire a joué pendant que le joueur tenait une pièce : il la garde en main.
    const int kept = selected_, pressed = pressedSquare_;
    const bool dragged = dragging_;
    position_ = record.shown();
    lastFrom_ = view > 0 ? record.moves()[view - 1].from : -1;
    lastTo_ = view > 0 ? record.moves()[view - 1].to : -1;
    if (view > 0) {
        const int castled = chess::castlingOf(record.at(view - 1), record.moves()[view - 1]).kingTo;
        if (castled >= 0) lastTo_ = castled;
    }
    check_ = chess::isInCheck(position_, position_.sideToMove);
    mate_ = check_ && chess::legalMoves(position_).empty();
    king_ = -1;
    for (int square = 0; check_ && square < 64; ++square) {
        const chess::Piece piece = position_.squares[square];
        if (piece.type == chess::PieceType::King && piece.color == position_.sideToMove) king_ = square;
    }
    const bool lively = forward && !app.motion.still;
    alarmAt_ = check_ && lively ? app.now() + static_cast<Uint32>(act_.travel * 8 / 10) : 0;
    calm_ = was && !check_ && lively ? before : -1;
    calmAt_ = calm_ >= 0 ? app.now() + static_cast<Uint32>(act_.travel) : 0;
    selected_ = promotionTo_ = pressedSquare_ = hint = -1;
    dragging_ = false;
    targets_.clear();
    if (premover && kept >= 0) {
        const chess::Piece piece = board().squares[kept];
        if (piece.type != chess::PieceType::Empty && piece.color == *premover) {
            select(kept);
            pressedSquare_ = pressed;
            dragging_ = dragged;
        }
    }
}

void BoardView::reject(App& app, const chess::Move& move) {
    wrong = move.to;
    if (!app.motion.still) refusal_ = {position_.squares[move.from], move.from, move.to, dropped_, app.now()};
    dropped_ = false;
    selected_ = -1;
    targets_.clear();
}

chess::Position BoardView::board() const {
    chess::Position result = position_;
    if (!premoving()) return result;
    for (const chess::Move& move : premoves_) {
        result.sideToMove = *premover;
        chess::Undo undo;
        chess::makeMove(result, move, undo);
    }
    return result;
}

void BoardView::clearPremoves() {
    if (premoves_.empty()) return;
    premoves_.clear();
    selected_ = promotionTo_ = pressedSquare_ = -1;
    dragging_ = false;
    targets_.clear();
}

std::optional<chess::Move> BoardView::takePremove(const chess::Position& position) {
    if (premoves_.empty()) return std::nullopt;
    const chess::Move move = premoves_.front();
    const std::vector<chess::Move> legal = chess::legalMovesFrom(position, move.from);
    if (std::find(legal.begin(), legal.end(), move) == legal.end()) {
        clearPremoves();
        return std::nullopt;
    }
    premoves_.erase(premoves_.begin());
    dropped_ = true;  // la pièce est déjà affichée à l'arrivée
    return move;
}

void BoardView::slide(App& app, const chess::Position& before, const chess::Move& move, bool backwards) {
    const bool plain = app.motion.still, placed = dropped_ && !backwards;
    const auto add = [&](chess::Piece piece, int from, int to, int wait, int ms, float high) {
        if (backwards) std::swap(from, to);
        if (placed) wait = ms = 0, from = to;
        else if (plain) wait = 0, ms = PlainMs, high = 0;
        act_.slides.push_back({piece, from, to, wait, ms, high});
        act_.travel = std::max(act_.travel, wait + ms);
    };
    const chess::Piece piece = before.squares[move.from];
    const chess::Castling castling = chess::castlingOf(before, move);
    act_.at = app.now();
    act_.mover = piece.color;
    if (castling.kingTo >= 0) {
        // La tour saute par-dessus son roi.
        add(piece, move.from, castling.kingTo, 0, 210, 12);
        add(before.squares[castling.rookFrom], castling.rookFrom, castling.rookTo, 50, 260, 74);
        return;
    }
    const bool knight = piece.type == chess::PieceType::Knight;
    add(piece, move.from, move.to, 0, knight ? KnightMs : StepMs, knight ? 54 : 12);
    if (backwards || plain) return;
    act_.promoted = move.promotion != chess::PieceType::Empty;
    // Au bout du plateau, le pion attendait déjà le choix sur sa case : la prise est faite.
    if (chess::isCapture(before, move) && !(placed && act_.promoted)) {
        act_.takenAt = before.squares[move.to].type != chess::PieceType::Empty ? move.to : move.from / 8 * 8 + move.to % 8;
        act_.taken = before.squares[act_.takenAt];
    }
}

bool BoardView::animating(const App& app) const {
    return !act_.slides.empty() && app.now() - act_.at < static_cast<Uint32>(act_.travel);
}

int BoardView::squareAt(int x, int y) const {
    const int size = rect.w / 8;
    if (x < rect.x || y < rect.y || x >= rect.x + size * 8 || y >= rect.y + size * 8) return -1;
    int file = (x - rect.x) / size, rank = 7 - (y - rect.y) / size;
    if (flipped) {
        file = 7 - file;
        rank = 7 - rank;
    }
    return rank * 8 + file;
}

SDL_Rect BoardView::squareRect(int square) const {
    const int size = rect.w / 8;
    int file = square % 8, rank = square / 8;
    if (flipped) {
        file = 7 - file;
        rank = 7 - rank;
    }
    return {rect.x + file * size, rect.y + (7 - rank) * size, size, size};
}

SDL_Rect BoardView::promotionRect(int index) const {
    return {rect.x + rect.w / 2 - 240 + index * 122, rect.y + rect.h / 2 - 30, 114, 114};
}

void BoardView::select(int square) {
    selected_ = square;
    targets_ = premoving() ? chess::premovesFrom(board(), square) : chess::legalMovesFrom(position_, square);
}

bool BoardView::cancel() {
    dragging_ = false;
    if (promotionTo_ >= 0) {
        promotionTo_ = -1;
        return true;
    }
    if (selected_ < 0) {
        const bool planned = !premoves_.empty();
        clearPremoves();
        return planned;
    }
    selected_ = -1;
    targets_.clear();
    return true;
}

std::optional<chess::Move> BoardView::attempt(int square) {
    for (const chess::Move& move : targets_) {
        if (move.to != square) continue;
        if (move.promotion != chess::PieceType::Empty) {
            promotionTo_ = square;
            promotionFocus_ = 0;
            return std::nullopt;
        }
        return move;
    }
    // Chess960 : on roque en touchant sa tour, ou l'arrivée du roi si aucun autre coup n'y mène.
    for (const chess::Move& move : targets_) {
        if (chess::castlingOf(board(), move).kingTo == square) return move;
    }
    return std::nullopt;
}

std::optional<chess::Move> BoardView::update(App& app, const Input& input, bool canMove, bool keys) {
    rect = place.board;
    const int held = selected_, promoting = promotionTo_, focus = promotionFocus_;
    const std::optional<chess::Move> move = choose(app, input, canMove, keys);
    if (selected_ >= 0 && selected_ != held) app.audio.play("leve", 0.3F);  // à peine un doigt sur le feutre : on en choisit des dizaines par partie
    if (promotionTo_ >= 0 && promoting < 0) app.audio.play("choix", Telling);
    else if (promotionTo_ >= 0 && focus != promotionFocus_) app.audio.play("cran", Telling);
    if (!move || !premoving()) return move;
    premoves_.push_back(*move);
    selected_ = -1;
    targets_.clear();
    dropped_ = false;
    app.audio.play("pose", Quiet);
    return std::nullopt;
}

std::optional<chess::Move> BoardView::choose(App& app, const Input& input, bool canMove, bool keys) {
    if (!canMove && (selected_ >= 0 || promotionTo_ >= 0)) {
        if (promotionTo_ >= 0) cancel();
        if (selected_ >= 0) cancel();
    }
    const auto promoted = [&](int index) -> std::optional<chess::Move> {
        const chess::Move move{selected_, promotionTo_, promotions[index]};
        promotionTo_ = -1;
        dropped_ = !premoving();  // le pion est déjà au bout du plateau
        return move;
    };
    if (promotionTo_ >= 0) {
        if (input.action == Action::Left || input.action == Action::Up) promotionFocus_ = (promotionFocus_ + 3) % 4;
        if (input.action == Action::Right || input.action == Action::Down) promotionFocus_ = (promotionFocus_ + 1) % 4;
        if (input.action == Action::Confirm) return promoted(promotionFocus_);
        if (input.tapped) {
            const SDL_Point point{input.x, input.y};
            for (int i = 0; i < 4; ++i) {
                const SDL_Rect choice = promotionRect(i);
                if (SDL_PointInRect(&point, &choice)) return promoted(i);
            }
            promotionTo_ = -1;
        }
        return std::nullopt;
    }

    if (keys && input.direction()) {
        int file = cursor % 8, rank = cursor / 8;
        const int sign = flipped ? -1 : 1;
        if (input.action == Action::Up) rank += sign;
        if (input.action == Action::Down) rank -= sign;
        if (input.action == Action::Left) file -= sign;
        if (input.action == Action::Right) file += sign;
        cursor = std::clamp(rank, 0, 7) * 8 + std::clamp(file, 0, 7);
    }
    if (!canMove) return std::nullopt;
    if (animating(app)) {
        // Jouer vite ne doit perdre aucun geste : il termine l'animation. Sauf si le plateau va tourner.
        if (turning) return std::nullopt;
        if (input.pressed || (keys && input.action == Action::Confirm)) act_ = {};
    }

    const chess::Position shown = board();
    const chess::Color mover = premoving() ? *premover : position_.sideToMove;
    const auto target = [&](int square) {
        return std::any_of(targets_.begin(), targets_.end(), [&](const chess::Move& move) { return move.to == square; });
    };
    // Un coup peut viser une de ses propres pièces : roque en Chess960, ou reprise prévue après un échange.
    const auto own = [&](int square) {
        const chess::Piece piece = shown.squares[square];
        return piece.type != chess::PieceType::Empty && piece.color == mover && !(selected_ >= 0 && selected_ != square && target(square));
    };
    if (keys && input.action == Action::Confirm) {
        if (selected_ == cursor) {
            cancel();
        } else if (own(cursor)) {
            select(cursor);
        } else if (selected_ >= 0) {
            const std::optional<chess::Move> move = attempt(cursor);
            if (!move && promotionTo_ < 0) cancel();
            return move;
        }
    }

    const int square = squareAt(input.x, input.y);
    if (input.held || input.released) {
        dragX_ = input.x;
        dragY_ = input.y;
    }
    if (input.pressed) {
        refusal_ = {};
        pressedSquare_ = square;
        dragging_ = false;
        if (square >= 0 && own(square)) {
            cursor = square;
            wasSelected_ = selected_ == square;
            select(square);
            dragging_ = true;
        } else if (square >= 0 && selected_ < 0) {
            clearPremoves();  // toucher une case vide annule les pré-coups
        }
    }
    if (input.released && pressedSquare_ >= 0) {
        const int from = pressedSquare_;
        const bool dragged = dragging_;
        pressedSquare_ = -1;
        dragging_ = false;
        if (square < 0 || selected_ < 0) return std::nullopt;
        if (dragged && square == from) {
            if (wasSelected_) cancel();
        } else if (dragged || square == from) {
            cursor = square;
            const std::optional<chess::Move> move = attempt(square);
            if (move) dropped_ = dragged;
            else if (!dragged && promotionTo_ < 0) cancel();
            return move;
        }
    }
    return std::nullopt;
}

// Une pièce dans sa case, écrasée ou penchée autour de son pied.
void BoardView::put(App& app, chess::Piece piece, const SDL_Rect& cell, const Pose& pose, Uint8 alpha, bool scared) const {
    Gfx& gfx = app.gfx;
    const float unit = cell.w / 90.0F, x = cell.x + pose.dx * unit, y = cell.y + pose.dy * unit, size = static_cast<float>(cell.w), inset = gfx.cats() ? 0.0F : size / 20;
    const SDL_FPoint foot{x + size / 2, y + size * pose.foot};
    const Gfx::Squashed squashed(gfx, foot, pose.sx, pose.sy);
    const Gfx::Spun spun(gfx, foot, pose.turn * 180 / Pi);
    if (mice && piece.color == chess::Color::Black) gfx.draw("souris/bp", x, y, size / 1000);
    else gfx.pieceAt(piece, SDL_FRect{x + inset, y + inset, size - 2 * inset, size - 2 * inset}, alpha, scared);
}

// D'une case à l'autre, u de 0 à 1 : un chat bondit et s'étire, une pièce classique est soulevée puis reposée.
void BoardView::hop(App& app, const Slide& slide, float u) const {
    const SDL_Rect a = squareRect(slide.from), b = squareRect(slide.to);
    const float unit = a.w / 90.0F, e = smooth(u), dx = (b.x - a.x) * e, dy = (b.y - a.y) * e;
    Pose pose{dx / unit, dy / unit};
    if (slide.high > 0) {
        const bool cats = app.gfx.cats();
        const float v = cats ? std::sin(Pi * std::clamp(u, 0.0F, 1.0F)) : smooth(std::min({1.0F, 4 * u, 4 * (1 - u)}));
        shadow(app, a.x + dx + 45 * unit, a.y + dy + 80 * unit, (cats ? 26 - v * 4 : 27) * unit, 7 * unit, 0.17F * v);
        pose.dy -= v * (cats ? slide.high : slide.high > 40 ? 26 : 9);
        pose.sx = cats ? 1 - 0.07F * v : 1 + 0.07F * v;
        pose.sy = 1 + (cats ? 0.12F : 0.07F) * v;
        if (cats) pose.turn = std::clamp((b.x - a.x) / unit / 360, -1.0F, 1.0F) * 0.16F * std::sin(2 * Pi * u);
    }
    put(app, slide.piece, a, pose);
}

namespace {

float becomeSeconds(chess::PieceType type, bool cats) {
    if (!cats) return 0.32F;
    return type == chess::PieceType::Knight ? 0.72F : type == chess::PieceType::Bishop ? 0.52F : 0.78F;
}

}  // namespace

// Le pion promu, u secondes après le choix. Dame : une couronne tombe ; tour : des créneaux ; fou : un coup de griffe en
// biais ; cavalier : un bond en se retournant. Une pièce classique remplace simplement le pion.
void BoardView::become(App& app, chess::Piece piece, const SDL_Rect& cell, float u) const {
    using chess::PieceType;
    const chess::Piece pawn{PieceType::Pawn, piece.color};
    const float unit = cell.w / 90.0F;
    const auto ring = [](float k, float size) { const float wave = size * (1 - std::clamp(k, 0.0F, 1.0F)) * std::cos(std::clamp(k, 0.0F, 1.0F) * 4.7F); return Pose{0, 0, 1 + wave * 0.6F, 1 - wave}; };
    if (!app.gfx.cats()) {
        const float low = smooth(u / 0.1F), up = over((u - 0.1F) / 0.2F, 1.4F);
        if (u < 0.1F) put(app, pawn, cell, {0, 0, 1, 1 - 0.7F * low});
        else put(app, piece, cell, {0, 0, 1, 0.3F + 0.7F * up});
        return;
    }
    if (piece.type == PieceType::Queen || piece.type == PieceType::Rook) {
        constexpr float Land = 0.42F;
        const float v = u - Land, low = smooth((u - 0.02F) / 0.12F);
        if (v < 0.08F) put(app, pawn, cell, {0, 0, 1 + 0.1F * low + 0.2F * smooth(v / 0.08F), 1 - 0.3F * low - 0.25F * smooth(v / 0.08F)});
        else put(app, piece, cell, {0, 0, along(v, {{0.08F, 1.3F}, {0.2F, 0.95F}, {0.35F, 1}}), along(v, {{0.08F, 0.45F}, {0.2F, 1.06F}, {0.35F, 1}})});
        if (v >= 0.08F) return;
        // Elle arrive d'en haut, s'arrête au-dessus de la tête, puis tombe dessus.
        const float drop = along(u, {{0, -40}, {0.16F, 18, [](float k) { return over(k); }}, {0.26F, 15}, {Land, 40, fallIn}}) + (v > 0 ? v * 260 : 0);
        const float x = cell.x + 45 * unit, y = cell.y + drop * unit;
        const Gfx::Spun spun(app.gfx, {x, y}, along(u, {{0, 0.6F}, {0.16F, -0.06F}, {0.26F, 0}}) * 180 / Pi);
        app.gfx.draw(piece.type == PieceType::Queen ? "signe/couronne" : "signe/creneaux", x, y, unit);
        return;
    }
    if (piece.type == PieceType::Bishop) {
        constexpr float Land = 0.26F;
        const float v = u - Land;
        if (v < 0) put(app, pawn, cell, {0, 0, 1 + shiver(u, 0.1F, 0.16F, 0.06F, 14), 1, shiver(u, 0.1F, 0.16F, 0.08F, 12)});
        else put(app, piece, cell, ring(v / 0.24F, 0.12F));
        const float q = part(u, 0.06F, 0.2F), f = part(u, 0.2F, 0.36F);
        if (q <= 0 || f >= 1) return;
        std::vector<SDL_FPoint> points;
        for (int side = 0; side < 2; ++side) {
            for (int i = 0; i <= 10; ++i) {
                const float k = side == 0 ? f + (q - f) * i / 10 : q - (q - f) * i / 10, wide = (side == 0 ? -4.5F : 4.5F) * std::sin(Pi * i / 10);
                points.push_back({cell.x + (84 - k * 78 + wide) * unit, cell.y + (2 + k * 82 + wide) * unit});
            }
        }
        app.gfx.polygon(points, ink::Red);
        return;
    }
    constexpr float Land = 0.46F;
    const float crouch = smooth(u / 0.1F), j = part(u, 0.1F, Land), high = std::sin(Pi * j) * 30, v = u - Land;
    if (v >= 0) return put(app, piece, cell, ring(v / 0.24F, 0.2F));
    shadow(app, cell.x + 45 * unit, cell.y + 80 * unit, 22 * unit, 6 * unit, 0.16F * std::sin(Pi * j));
    if (j <= 0) put(app, pawn, cell, {0, 0, 1 + 0.12F * crouch, 1 - 0.24F * crouch});
    else put(app, j < 0.5F ? pawn : piece, cell, {0, -high, std::max(0.08F, std::fabs(std::cos(Pi * j))), 1 + 0.12F * std::sin(Pi * j), -0.12F * std::sin(2 * Pi * j)});
}

// Ce que laisse une prise : trois griffures tracées une à une puis effacées par le haut, ou des coups de dents.
void BoardView::claws(App& app, const SDL_Rect& cell, Signs signs, float drawn, float gone) const {
    const float x = static_cast<float>(cell.x), y = static_cast<float>(cell.y), unit = cell.w / 90.0F;
    if (signs != Signs::Cats) {
        const float k = over(drawn, 1.4F);
        const Gfx::Clipped clipped(app.gfx, cell);
        const Gfx::Squashed squashed(app.gfx, {x + cell.w / 2.0F, y + cell.h / 2.0F}, 1.9F - 0.9F * k, 1.9F - 0.9F * k);
        return app.gfx.draw(signs == Signs::Mice ? "signe/croque" : "signe/anneau", x, y, unit, static_cast<Uint8>(255 * std::clamp(drawn * 3, 0.0F, 1.0F) * (1 - gone)));
    }
    if (drawn >= 1.12F && gone <= 0) return app.gfx.draw("signe/griffes", x, y, unit);
    // Les courbes de signe/griffes : le dos, puis le ventre.
    static constexpr float curves[3][2][8] = {
        {{50, 3, 33, 20.5F, 17, 38.8F, 2, 58}, {2, 58, 26, 46.7F, 42, 28.3F, 50, 3}},
        {{74, 4, 52.3F, 30.5F, 31.6F, 57.9F, 12, 86}, {12, 86, 42.2F, 65.9F, 62.9F, 38.6F, 74, 4}},
        {{88, 30, 71.6F, 48.5F, 56.3F, 67.8F, 42, 88}, {42, 88, 65.7F, 75.3F, 81, 56, 88, 30}}};
    for (int i = 0; i < 3; ++i) {
        const float q = part(drawn, i * 0.22F, i * 0.22F + 0.56F), f = part(gone, i * 0.15F, i * 0.15F + 0.7F);
        if (q - f < 0.03F) continue;
        std::vector<SDL_FPoint> points;
        for (int side = 0; side < 2; ++side) {
            const float* c = curves[i][side];
            for (int n = 0; n <= 12; ++n) {
                const float k = side == 0 ? f + (q - f) * n / 12 : 1 - q + (q - f) * n / 12, m = 1 - k, b0 = m * m * m, b1 = 3 * m * m * k, b2 = 3 * m * k * k, b3 = k * k * k;
                const SDL_FPoint at{x + (b0 * c[0] + b1 * c[2] + b2 * c[4] + b3 * c[6]) * unit, y + (b0 * c[1] + b1 * c[3] + b2 * c[5] + b3 * c[7]) * unit};
                if (points.empty() || std::hypot(at.x - points.back().x, at.y - points.back().y) > 0.2F) points.push_back(at);
            }
        }
        if (points.size() > 3) app.gfx.polygon(points, ink::Red);
    }
}

// La case du roi menacé, since secondes après l'échec : les rayons jaillissent ; calm : ils rentrent.
void BoardView::alarm(App& app, const SDL_Rect& cell, chess::Color side, float since, float calm) const {
    Gfx& gfx = app.gfx;
    const Signs signs = gfx.signs(side);
    const float unit = cell.w / 90.0F, x = cell.x + cell.w / 2.0F, y = cell.y + cell.h / 2.0F, k = over(since / 0.2F, 2.2F) * (1 - smooth(calm));
    if (signs == Signs::Classic) return gfx.fill(cell, withAlpha(ink::Red, static_cast<Uint8>(255 * std::clamp(k, 0.0F, 1.0F))));
    if (since > 0.4F && calm <= 0) return gfx.draw(signs == Signs::Mice ? "signe/gueule" : "signe/herisse", static_cast<float>(cell.x), static_cast<float>(cell.y), unit);
    const Gfx::Clipped clipped(gfx, cell);
    if (signs == Signs::Mice) {  // la gueule se referme sur lui
        const Gfx::Squashed squashed(gfx, {x, y}, 1, 1 + std::max(0.0F, 1 - k) * 0.8F);
        return gfx.draw("signe/gueule", static_cast<float>(cell.x), static_cast<float>(cell.y), unit, static_cast<Uint8>(255 * std::clamp(k * 2, 0.0F, 1.0F)));
    }
    if (k > 0.9F) gfx.fill(cell, ink::Red);
    const float turn = (1 - std::clamp(since / 0.3F, 0.0F, 1.0F)) * 0.5F, reach = 80 * unit * std::max(0.0F, k);
    for (int i = 0; i < 12; ++i) {
        const float from = turn + 0.01F + i * Pi / 6, to = from + 0.24F;
        gfx.triangle({x, y}, {x + reach * std::cos(from), y + reach * std::sin(from)}, {x + reach * std::cos(to), y + reach * std::sin(to)}, ink::Amber);
    }
}

// Le plateau fait un demi-tour d'un seul élan, et les pièces restent droites. false : il ne tourne pas.
bool BoardView::drawTurning(App& app, const chess::Position& shown) {
    if (facing_ != flipped) {
        facingAt_ = facing_ && !app.motion.still ? app.now() : 0;
        facing_ = flipped;
    }
    if (facingAt_ == 0) return false;
    const float v = (app.now() - facingAt_) / static_cast<float>(TurnMs);
    if (v >= 1) {
        facingAt_ = 0;
        return false;
    }
    const float turn = v * v * v * (v * (6 * v - 15) + 10), scale = 1 - 0.32F * smooth(v / 0.4F) * smooth((1 - v) / 0.4F);
    // L'ancien sens, tourné peu à peu.
    std::array<SDL_Color, 64> painted{};
    flipped = !flipped;
    const auto place = [&](int square) { const SDL_Rect cell = squareRect(square); return SDL_Point{(cell.x - rect.x) / cell.w, (cell.y - rect.y) / cell.w}; };
    for (const int square : {lastFrom_, lastTo_}) {
        if (square < 0) continue;
        const SDL_Point at = place(square);
        painted[static_cast<std::size_t>(at.y * 8 + at.x)] = app.theme().last;
    }
    const Gfx::Clipped clipped(app.gfx, rect);
    app.gfx.fill(rect, app.theme().back);
    app.gfx.turnedBoard(rect, 180 * turn, scale, painted);
    const float c = std::cos(Pi * turn) * scale, s = std::sin(Pi * turn) * scale, size = rect.w / 8.0F, half = rect.w / 2.0F;
    std::vector<std::pair<SDL_FPoint, chess::Piece>> pieces;
    for (int square = 0; square < 64; ++square) {
        if (shown.squares[square].type == chess::PieceType::Empty) continue;
        const SDL_Point at = place(square);
        const float x = (at.x + 0.5F) * size - half, y = (at.y + 0.5F) * size - half;
        pieces.push_back({{rect.x + half + x * c - y * s, rect.y + half + x * s + y * c}, shown.squares[square]});
    }
    flipped = !flipped;
    std::sort(pieces.begin(), pieces.end(), [](const auto& a, const auto& b) { return a.first.y < b.first.y; });
    for (const auto& [at, piece] : pieces) {
        const SDL_Rect cell{static_cast<int>(std::lround(at.x - size / 2)), static_cast<int>(std::lround(at.y - size / 2)), static_cast<int>(size), static_cast<int>(size)};
        Pose pose;
        pose.sx = pose.sy = scale;
        pose.foot = 0.5F;
        put(app, piece, cell, pose);
    }
    return true;
}

void BoardView::draw(App& app, bool showCursor) {
    if (app.top() != nullptr) app.top()->quiet = true;
    if (tall()) rect = place.board;
    Gfx& gfx = app.gfx;
    chess::Position shown = board();
    if (drawTurning(app, shown)) return;
    const Theme& t = app.theme();
    const int size = rect.w / 8;
    const bool still = app.motion.still, cats = gfx.cats();
    const auto since = [&](Uint32 at) { return still || at == 0 ? 9.0F : static_cast<Sint32>(app.now() - at) / 1000.0F; };
    if (raised_ != selected_) raised_ = selected_, raisedAt_ = app.now();
    if (promotionTo_ < 0) choiceAt_ = 0;
    else {
        // Le pion va au bout du plateau, et y attend le choix.
        if (choiceAt_ == 0) choiceAt_ = app.now();
        shown.squares[promotionTo_] = shown.squares[selected_];
        shown.squares[selected_] = {};
    }
    const float unit = size / 90.0F;  // les signes sont dessinés pour une case de 90
    // Une case marquée se détache toujours des cases sombres : si sa couleur s'y confond, elle fonce.
    const auto seen = [&](SDL_Color color, SDL_Color deeper) {
        const SDL_Color dark = gfx.darkSquare();
        return std::abs(color.r - dark.r) + std::abs(color.g - dark.g) + std::abs(color.b - dark.b) < 85 ? deeper : color;
    };
    const SDL_Color Last = t.last, Fresh = seen(rgb(0x8fdcb3), rgb(0x3fb8a0)), Planned = seen(rgb(0x8fb4ff), rgb(0x6a8cf5)), Aimed = seen(rgb(0xffc2b3), rgb(0xff9b86)),
                    Threatened = seen(rgb(0xffb3cb), rgb(0xff86b0)), Refused = seen(rgb(0xff7a63), Danger);
    gfx.board(rect);
    std::vector<int> painted;
    const auto paint = [&](int square, SDL_Color color) {
        if (square < 0) return;
        gfx.fill(squareRect(square), color);
        painted.push_back(square);
    };
    paint(lastFrom_, Last);
    paint(lastTo_, Last);
    for (const int square : marked) paint(square, Fresh);
    for (const int square : attacked) paint(square, Threatened);
    if (premoving()) {
        for (const chess::Move& move : premoves_) {
            paint(move.from, Planned);
            paint(move.to, Planned);
        }
    }
    paint(selected_, t.accent);
    paint(hint, Fresh);
    paint(wrong, Refused);
    const auto cornerInk = [&](int square, bool light) {
        const bool covered = std::find(painted.begin(), painted.end(), square) != painted.end();
        return covered || !darkColor(light ? gfx.lightSquare() : gfx.darkSquare()) ? ink::Night : ink::Cream;
    };
    const auto at = [&](int column, int row) { return flipped ? row * 8 + 7 - column : (7 - row) * 8 + column; };

    // Les cases où aller et les prises : patte et griffures, fromage et grignotage, ou point et anneau.
    const Signs signs = gfx.signs(premoving() ? *premover : position_.sideToMove);
    const bool sliding = animating(app);
    const float moved = (app.now() - act_.at) / 1000.0F, landed = moved - act_.travel / 1000.0F, hit = moved - act_.travel * 0.0008F;  // secondes depuis le départ, l'arrivée, le choc
    // La pièce prise attend le choc, puis s'aplatit sur place ; une pièce classique bascule et s'efface.
    if (act_.takenAt >= 0) {
        const SDL_Rect cell = squareRect(act_.takenAt);
        const float u = hit / (cats ? 0.12F : 0.2F);
        if (u < 0) put(app, act_.taken, cell, {});
        else if (u < 1 && cats) put(app, act_.taken, cell, {0, 0, 1 + 0.25F * u, std::max(0.02F, 1 - smooth(u))});
        else if (u < 1) {
            const float way = squareRect(act_.slides[0].to).x >= squareRect(act_.slides[0].from).x ? 1.0F : -1.0F;
            put(app, act_.taken, cell, {way * 20 * u, 0, 1, 1, way * 1.3F * fallIn(u + 0.25F)}, static_cast<Uint8>(255 * (1 - smooth((u - 0.35F) / 0.65F))));
        }
    }
    std::vector<std::pair<int, float>> paws;  // et leur taille : elles naissent une à une, en s'éloignant de la pièce
    const float chosen = since(raisedAt_);
    const auto birth = [&](int square, float length) {
        if (selected_ < 0) return 1.0F;
        const int away = std::max(std::abs(square % 8 - selected_ % 8), std::abs(square / 8 - selected_ / 8));
        return (chosen - 0.04F - away * 0.045F) / length;
    };
    if (promotionTo_ < 0 && dots.value_or(app.settings.legalMoves)) {
        for (const chess::Move& move : targets_) {
            const SDL_Rect cell = squareRect(move.to);
            const bool castling = chess::castlingOf(shown, move).kingTo >= 0;
            const bool taken = shown.squares[move.to].type != chess::PieceType::Empty || chess::isCapture(shown, move);
            const float k = birth(move.to, taken ? 0.2F : 0.16F);
            if (k <= 0) continue;
            if (taken && !castling) {
                paint(move.to, Aimed);
                claws(app, cell, signs, std::min(1.2F, k * 1.2F), 0);
            } else {
                if (taken) paint(move.to, Last);
                paws.push_back({move.to, over(k, 2.4F)});
            }
        }
    }
    const float feared = since(alarmAt_), eased = since(calmAt_) / 0.25F;
    const int scared = check_ && feared > 0 ? king_ : -1;
    if (scared >= 0) alarm(app, squareRect(scared), position_.sideToMove, feared, 0);
    if (calm_ >= 0 && eased < 1) alarm(app, squareRect(calm_), act_.mover, 9, std::max(0.0F, eased));
    else calm_ = -1;
    if (app.settings.coordinates && size >= 48) {
        for (int i = 0; i < 8; ++i) {
            const char rank = static_cast<char>(flipped ? '1' + i : '8' - i);
            const char file = static_cast<char>(flipped ? 'h' - i : 'a' + i);
            const int letter = tall() ? 12 : 15;
            gfx.text(std::string(1, rank), rect.x + (tall() ? 3 : 4), rect.y + i * size + 1, letter, withAlpha(cornerInk(at(0, i), i % 2 == 0), 178), Align::Left, Bold);
            gfx.text(std::string(1, file), rect.x + (i + 1) * size - (tall() ? 3 : 5), rect.y + rect.h - (tall() ? 16 : 21), letter, withAlpha(cornerInk(at(i, 7), i % 2 == 1), 178), Align::Right, Bold);
        }
    }
    const auto travelling = [&](int square) {
        return std::any_of(act_.slides.begin(), act_.slides.end(), [&](const Slide& s) { return s.to == square && moved * 1000 < s.wait + s.ms; });
    };
    for (int square = 0; square < 64; ++square) {
        const chess::Piece piece = shown.squares[square];
        if (piece.type == chess::PieceType::Empty || travelling(square)) continue;
        if (refusal_.from == square) continue;
        const SDL_Rect cell = squareRect(square);
        if (dragging_ && square == selected_) {
            put(app, piece, cell, {}, 90);
        } else if (square == scared) {
            // Il sursaute et tremble ; mat, il bascule et reste couché.
            const float fall = feared - 0.45F;
            const float jump = 1 + 0.28F * std::sin(Pi * std::clamp(feared / 0.22F, 0.0F, 1.0F));
            if (!mate_ || fall < 0) put(app, piece, cell, {shiver(feared, 0.1F, 0.7F, 4, 17), 0, jump, jump}, 255, true);
            else {
                const Gfx::Clipped clipped(gfx, cell);
                put(app, piece, cell, {0, fall > 0.42F ? 3.0F : 0, 0.94F, 0.94F, along(fall, {{0, 0}, {0.12F, -0.14F}, {0.42F, 1.571F, fallIn}, {0.52F, 1.4F}, {0.62F, 1.571F}, {0.68F, 1.52F}, {0.74F, 1.571F}}), 0.5F}, 255, true);
            }
        } else if (act_.promoted && square == act_.slides[0].to && landed < becomeSeconds(piece.type, cats) && !still) {
            become(app, piece, cell, landed);
        } else if (square == selected_ && !still) {
            // Choisie, elle se soulève et frétille.
            const float k = over(chosen / 0.16F, 2.4F);
            shadow(app, cell.x + 45 * unit, cell.y + 80 * unit, 24 * unit, 6 * unit, 0.16F * std::clamp(k, 0.0F, 1.0F));
            put(app, piece, cell, {0, -9 * k, 1 + 0.07F * k, 1 + 0.07F * k, cats ? shiver(chosen, 0.02F, 0.35F, 0.07F, 6) : 0});
        } else {
            Pose pose;
            const float arrived = square == promotionTo_ ? since(choiceAt_) : landed;
            if (!still && arrived >= 0 && arrived < LandMs / 1000.0F && (square == promotionTo_ || std::any_of(act_.slides.begin(), act_.slides.end(), [&](const Slide& s) { return s.to == square; }))) {
                // La pièce se tasse un peu en se posant.
                const float u = arrived * 1000 / LandMs, wave = cats ? 0.2F * (1 - u) * std::cos(u * 4.7F) : 0.05F * std::exp(-u * 4) * std::cos(u * 9);
                pose.sy = 1 - wave, pose.sx = 1 + wave * (cats ? 0.6F : 0.4F);
            }
            put(app, piece, cell, pose);
        }
    }
    if (refusal_.from >= 0) {
        // Il y va, secoue la tête, revient.
        const float u = (app.now() - refusal_.at) / 1000.0F, go = refusal_.dropped ? 0 : StepMs / 1000.0F;
        if (u < go) hop(app, {refusal_.piece, refusal_.from, refusal_.to}, u / go);
        else if (u < go + 0.42F) put(app, refusal_.piece, squareRect(refusal_.to), {shiver(u, go, 0.42F, 5, 6), 0, 1, 1, shiver(u, go, 0.42F, 0.24F, 6)});
        else if (u < go + 0.62F) hop(app, {refusal_.piece, refusal_.to, refusal_.from, 0, 0, 8}, (u - go - 0.42F) / 0.2F);
        else {
            put(app, refusal_.piece, squareRect(refusal_.from), {});
            refusal_ = {};
        }
    }
    for (const auto& [square, grown] : paws) {
        const SDL_Rect cell = squareRect(square);
        const bool castling = shown.squares[square].type != chess::PieceType::Empty;  // roque sur sa tour : dans le coin
        const SDL_Color contrast = cornerInk(square, (square / 8 + square) % 2 == 1);
        const char* const sign = signs == Signs::Mice ? "signe/fromage" : "signe/patte";
        if (signs == Signs::Classic) {
            const int x = castling ? cell.x + size * 5 / 6 : cell.x + size / 2, y = castling ? cell.y + size / 6 : cell.y + size / 2;
            gfx.circle(x, y, static_cast<int>(std::lround((castling ? size / 11 : size / 7) * grown)), castling ? ink::Night : withAlpha(contrast, darkColor(contrast) ? 105 : 150));
        } else if (castling) {
            gfx.sign(sign, {cell.x + size - size / 3, cell.y + 3, size / 3 - 3, size / 3 - 3}, 220);
        } else {
            const SDL_FPoint middle{cell.x + size / 2.0F, cell.y + size / 2.0F};
            const Gfx::Squashed squashed(gfx, middle, grown, grown);
            gfx.draw(sign, middle.x, middle.y, unit * 0.62F, darkColor(contrast) ? 140 : 230);
        }
    }
    // Un coup de griffe bref, sous la pièce qui arrive.
    if (act_.takenAt >= 0 && cats && hit > 0 && hit < 0.24F) claws(app, squareRect(act_.takenAt), gfx.signs(act_.mover), hit / 0.07F, (hit - 0.11F) / 0.13F);
    for (auto s = act_.slides.rbegin(); s != act_.slides.rend(); ++s) {
        if (moved * 1000 < s->wait + s->ms) hop(app, *s, std::max(0.0F, (moved * 1000 - s->wait) / s->ms));
    }
    const float half = size / 2.0F;
    const auto point = [&](const chess::Move& move, SDL_Color color) {
        const SDL_Rect a = squareRect(move.from), b = squareRect(move.to);
        gfx.arrow(a.x + half, a.y + half, b.x + half, b.y + half, 16, color);
    };
    for (const chess::Move& move : arrows) point(move, withAlpha(ink::Night, 200));
    if (threat) point(*threat, withAlpha(ink::Red, 235));
    if (arrow) point(*arrow, withAlpha(Good, 235));
    if (showCursor && !tall() && promotionTo_ < 0) {
        const SDL_Rect c = squareRect(cursor);
        const SDL_Color color = cornerInk(cursor, (cursor / 8 + cursor) % 2 == 1);
        const int wide = 8, arm = size * 28 / 90, far = size - arm;
        for (const SDL_Rect& side : {SDL_Rect{0, 0, arm, wide}, {0, wide, wide, arm - wide}, {far, 0, arm, wide}, {size - wide, wide, wide, arm - wide},
                                     {0, size - wide, arm, wide}, {0, far, wide, arm - wide}, {far, size - wide, arm, wide}, {size - wide, far, wide, arm - wide}}) {
            gfx.fill({c.x + side.x, c.y + side.y, side.w, side.h}, color);
        }
    }
    if (!badge.empty() && lastTo_ >= 0 && !sliding) {
        const SDL_Rect cell = squareRect(lastTo_);
        // Au coin de la case, sans sortir du plateau.
        medal(app, badge, {std::min(cell.x + size - 26, rect.x + rect.w - 40), std::max(cell.y - 14, rect.y), 40, 40});
    }
    if (dragging_ && selected_ >= 0) {
        const int big = size * 5 / 4;
        put(app, shown.squares[selected_], {dragX_ - big / 2, dragY_ - big * 3 / 4, big, big}, {});
    }
    if (promotionTo_ >= 0) {
        // Le choix s'ouvre en douceur, et ses quatre pièces se lèvent l'une après l'autre.
        const float open = since(choiceAt_) - 0.12F;
        if (open <= 0) return;
        gfx.fill(rect, withAlpha(t.deep, static_cast<Uint8>(170 * smooth(open / 0.14F))));
        const SDL_Rect box{rect.x + rect.w / 2 - 256, rect.y + rect.h / 2 - 104, 512, 204};
        const SDL_Color word = tile(app, box, t.deep);
        gfx.middle("Promouvoir en", box.x + 16, box.y + 38, 40, word, Align::Left, Title, 480);
        for (int i = 0; i < 4; ++i) gfx.fill(promotionRect(i), i % 2 == 0 ? gfx.lightSquare() : gfx.darkSquare());
        const SDL_Rect amber = app.motion.glide("promotion", promotionRect(promotionFocus_), 110);
        for (int i = 0; i < 4 && !tall(); ++i) {
            const SDL_Rect choice = promotionRect(i);
            SDL_Rect lit{};
            if (SDL_IntersectRect(&choice, &amber, &lit)) gfx.fill(lit, t.accent);
        }
        for (int i = 0; i < 4; ++i) {
            const SDL_Rect choice = promotionRect(i);
            const float up = over((open - 0.05F - i * 0.045F) / 0.18F, 2);
            if (open < 0.05F + i * 0.045F) continue;
            Pose pose;
            pose.sx = pose.sy = std::max(0.02F, up);
            put(app, {promotions[i], premoving() ? *premover : position_.sideToMove}, {choice.x + 7, choice.y + 7, 100, 100}, pose);
        }
    }
}
