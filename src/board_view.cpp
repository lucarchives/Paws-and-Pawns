#include "board_view.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

constexpr Uint32 SlideMs = 170;
constexpr chess::PieceType promotions[4] = {
    chess::PieceType::Queen, chess::PieceType::Rook, chess::PieceType::Bishop, chess::PieceType::Knight};

// Ce qu'on entend d'un coup : la pièce qui se pose à l'arrivée, puis ce que le coup a de particulier.
void sound(App& app, const std::string& san, int landing) {
    const auto has = [&](char c) { return san.find(c) != std::string::npos; };
    const bool cats = app.gfx.cats();
    const auto play = [&](const char* name, int delay = 0) { app.audio.play(name, 1, 1, landing + delay); };
    if (san.rfind("O-O", 0) == 0) play("roque");
    else if (has('x')) play(cats ? "prise" : "mange");
    else if (!has('=')) play("pose");
    if (san[0] == 'N' && landing > 0) app.audio.play("bond");
    if (has('=')) play(has('Q') ? "couronne" : has('R') ? "creneaux" : has('B') ? "entaille" : "cabriole");
    if (has('#')) play("tombe", 250);
    else if (has('+')) play(cats ? "echec" : "menace", 90);
}

}  // namespace

void BoardView::show(App& app, const GameRecord& record) {
    const std::size_t view = record.view();
    const std::string& key = record.keyAt(view);
    if (key == key_) return;
    slides_.clear();
    if (view > 0 && key_ == record.keyAt(view - 1)) {
        if (!dropped_) slide(record.at(view - 1), record.moves()[view - 1], false, app.now());
        sound(app, record.sans()[view - 1], dropped_ ? 0 : SlideMs - 20);
    } else if (view < record.size() && key_ == record.keyAt(view + 1)) {
        slide(record.at(view), record.moves()[view], true, app.now());
        app.audio.play("annule");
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

void BoardView::slide(const chess::Position& before, const chess::Move& move, bool backwards, Uint32 now) {
    const auto add = [&](chess::Piece piece, int from, int to) {
        if (backwards) std::swap(from, to);
        slides_.push_back({piece, from, to});
    };
    chess::Piece piece = before.squares[move.from];
    const chess::Castling castling = chess::castlingOf(before, move);
    if (move.promotion != chess::PieceType::Empty && !backwards) piece.type = move.promotion;
    if (castling.kingTo >= 0) {
        add(piece, move.from, castling.kingTo);
        add(before.squares[castling.rookFrom], castling.rookFrom, castling.rookTo);
    } else {
        add(piece, move.from, move.to);
    }
    slideAt_ = now;
}

bool BoardView::animating(const App& app) const {
    return !slides_.empty() && app.now() - slideAt_ < SlideMs;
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
    const int held = selected_, promoting = promotionTo_, focus = promotionFocus_;
    const std::optional<chess::Move> move = choose(app, input, canMove, keys);
    if (selected_ >= 0 && selected_ != held) {
        app.audio.play("leve");
        if (!targets_.empty() && dots.value_or(app.settings.legalMoves)) app.audio.play("pattes", 1, 1, 50);
    }
    if (promotionTo_ >= 0 && promoting < 0) app.audio.play("choix");
    else if (promotionTo_ >= 0 && focus != promotionFocus_) app.audio.play("cran");
    if (!move || !premoving()) return move;
    premoves_.push_back(*move);
    selected_ = -1;
    targets_.clear();
    dropped_ = false;
    app.audio.play("pose");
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
        if (input.pressed || (keys && input.action == Action::Confirm)) slides_.clear();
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

void BoardView::draw(App& app, bool showCursor) {
    if (app.top() != nullptr) app.top()->quiet = true;
    Gfx& gfx = app.gfx;
    const chess::Position shown = board();
    const Theme& t = app.theme();
    const int size = rect.w / 8;
    const float unit = size / 90.0F;  // les signes sont dessinés pour une case de 90
    static constexpr SDL_Color Last = rgb(0xffd58a), Fresh = rgb(0x8fdcb3), Planned = rgb(0x8fb4ff), Aimed = rgb(0xffc2b3), Threatened = rgb(0xffb3cb), Refused = rgb(0xff7a63);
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

    // Les cases où aller : une patte ; une prise : trois griffures.
    const bool sliding = animating(app);
    std::vector<int> paws;
    if (promotionTo_ < 0 && dots.value_or(app.settings.legalMoves)) {
        for (const chess::Move& move : targets_) {
            const SDL_Rect cell = squareRect(move.to);
            const bool castling = chess::castlingOf(shown, move).kingTo >= 0;
            const bool taken = shown.squares[move.to].type != chess::PieceType::Empty || chess::isCapture(shown, move);
            if (taken && !castling) {
                paint(move.to, Aimed);
                gfx.draw("signe/griffes", static_cast<float>(cell.x), static_cast<float>(cell.y), unit);
            } else {
                if (taken) paint(move.to, Last);
                paws.push_back(move.to);
            }
        }
    }
    int scared = -1;
    if (check_) {
        for (int square = 0; square < 64; ++square) {
            const chess::Piece piece = position_.squares[square];
            if (piece.type == chess::PieceType::King && piece.color == position_.sideToMove) scared = square;
        }
        const SDL_Rect cell = squareRect(scared);
        gfx.draw("signe/herisse", static_cast<float>(cell.x), static_cast<float>(cell.y), unit);
    }
    if (app.settings.coordinates && size >= 48) {
        for (int i = 0; i < 8; ++i) {
            const char rank = static_cast<char>(flipped ? '1' + i : '8' - i);
            const char file = static_cast<char>(flipped ? 'h' - i : 'a' + i);
            gfx.text(std::string(1, rank), rect.x + 4, rect.y + i * size + 1, 15, withAlpha(cornerInk(at(0, i), i % 2 == 0), 178), Align::Left, Bold);
            gfx.text(std::string(1, file), rect.x + (i + 1) * size - 5, rect.y + rect.h - 21, 15, withAlpha(cornerInk(at(i, 7), i % 2 == 1), 178), Align::Right, Bold);
        }
    }
    const int inset = gfx.cats() ? 0 : size / 20;
    for (int square = 0; square < 64; ++square) {
        const chess::Piece piece = shown.squares[square];
        if (piece.type == chess::PieceType::Empty) continue;
        if (sliding && std::any_of(slides_.begin(), slides_.end(),
                                   [&](const Slide& s) { return s.to == square; })) continue;
        const SDL_Rect cell = squareRect(square);
        gfx.piece(piece, {cell.x + inset, cell.y + inset, size - 2 * inset, size - 2 * inset},
                  dragging_ && square == selected_ ? 90 : 255, square == scared);
    }
    for (const int square : paws) {
        const SDL_Rect cell = squareRect(square);
        if (shown.squares[square].type != chess::PieceType::Empty) {
            gfx.sign("signe/patte", {cell.x + size - size / 3, cell.y + 3, size / 3 - 3, size / 3 - 3}, 220);  // roque sur sa tour
        } else {
            gfx.draw("signe/patte", cell.x + size / 2.0F, cell.y + size / 2.0F, unit * 0.62F, darkColor(cornerInk(square, (square / 8 + square) % 2 == 1)) ? 140 : 230);
        }
    }
    if (sliding) {
        const float t01 = (app.now() - slideAt_) / static_cast<float>(SlideMs);
        const float eased = t01 * t01 * (3 - 2 * t01);
        for (const Slide& s : slides_) {
            const SDL_Rect a = squareRect(s.from), b = squareRect(s.to);
            gfx.piece(s.piece, {a.x + inset + static_cast<int>((b.x - a.x) * eased),
                                a.y + inset + static_cast<int>((b.y - a.y) * eased),
                                size - 2 * inset, size - 2 * inset});
        }
    }
    const float half = size / 2.0F;
    const auto point = [&](const chess::Move& move, SDL_Color color) {
        const SDL_Rect a = squareRect(move.from), b = squareRect(move.to);
        gfx.arrow(a.x + half, a.y + half, b.x + half, b.y + half, 16, color);
    };
    for (const chess::Move& move : arrows) point(move, withAlpha(ink::Night, 200));
    if (threat) point(*threat, withAlpha(ink::Red, 235));
    if (arrow) point(*arrow, withAlpha(Good, 235));
    if (showCursor && promotionTo_ < 0) {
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
        gfx.piece(shown.squares[selected_], {dragX_ - big / 2, dragY_ - big * 3 / 4, big, big});
    }
    if (promotionTo_ >= 0) {
        gfx.fill(rect, withAlpha(t.deep, 170));
        const SDL_Rect box{rect.x + rect.w / 2 - 256, rect.y + rect.h / 2 - 104, 512, 204};
        const SDL_Color word = tile(app, box, t.deep);
        gfx.middle("Promouvoir en", box.x + 16, box.y + 38, 40, word, Align::Left, Title, 480);
        for (int i = 0; i < 4; ++i) {
            const SDL_Rect choice = promotionRect(i);
            gfx.fill(choice, i == promotionFocus_ ? t.accent : i % 2 == 0 ? gfx.lightSquare() : gfx.darkSquare());
            gfx.piece({promotions[i], premoving() ? *premover : position_.sideToMove}, {choice.x + 7, choice.y + 7, 100, 100});
        }
    }
}
