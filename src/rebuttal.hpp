#pragma once

#include "board_view.hpp"
#include "live_review.hpp"

#include <memory>
#include <optional>

// Pourquoi c'est faux : le coup refusé reste en place, et l'adversaire y répond.
class Rebuttal {
public:
    void open(App& app, BoardView& board, const chess::Position& position, const chess::Move& move);
    void close();
    bool active() const { return tried_ != nullptr; }
    // À appeler tant que c'est ouvert. true : refermé, et l'action en cours poursuit son chemin.
    bool update(App& app, BoardView& board, const GameRecord& record, const Input& input);
    std::string headline(const App& app) const;
    std::string text() const { return why_ ? why_->text : "Voyons pourquoi..."; }

private:
    std::unique_ptr<GameRecord> tried_;
    MoveCheck check_;
    std::optional<Refutation> why_;
    Uint32 at_ = 0;
};
