#include "rebuttal.hpp"

#include "widgets.hpp"

void Rebuttal::open(App& app, BoardView& board, const chess::Position& position, const chess::Move& move) {
    tried_ = std::make_unique<GameRecord>(position);
    tried_->play(move);
    why_.reset();
    at_ = app.now();
    board.wrong = move.to;
    check_.ask(position, move);
    board.show(app, *tried_);
}

void Rebuttal::close() {
    check_.cancel();
    tried_.reset();
    why_.reset();
}

bool Rebuttal::update(App& app, BoardView& board, const GameRecord& record, const Input& input) {
    const SDL_Point point{input.x, input.y};
    if (input.action != Action::None || (input.pressed && SDL_PointInRect(&point, &board.rect))) {
        close();
        board.reset();
        board.wrong = -1;
        board.threat.reset();
        board.show(app, record);
        return input.action != Action::Confirm;
    }
    if (!why_) why_ = check_.take();
    if (why_ && why_->reply && tried_->size() == 1 && app.now() - at_ > 700) {
        tried_->play(*why_->reply);
        board.threat = why_->reply;
    }
    board.show(app, *tried_);
    return false;
}

std::string Rebuttal::headline(const App& app) const {
    return why_ && why_->reply ? say("Réponse : {0}", {app.san(chess::toSan(tried_->at(1), *why_->reply))}) : tr("Ce n'est pas le bon coup");
}
