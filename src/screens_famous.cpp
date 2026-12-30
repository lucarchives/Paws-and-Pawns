// Parties célèbres des grands joueurs : les regarder commentées, ou deviner leurs coups.
#include "board_view.hpp"
#include "famous_games.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>

namespace {

using chess::Color;

const FamousPlayer& playerOf(const FamousGame& game) {
    for (const FamousPlayer& player : famousPlayers()) if (std::string(player.key) == game.player) return player;
    return famousPlayers().front();
}

int bestOf(const App& app, const FamousGame& game) {
    const auto found = app.settings.famousBest.find(game.player);
    return found == app.settings.famousBest.end() ? -1 : found->second;
}

class FamousGameScreen : public Screen {
public:
    FamousGameScreen(const FamousGame& game, bool guess) : game_(game), guess_(guess), moves_(chess::parsePgn(game.line).moves) {
        for (const chess::Move& move : moves_) {
            if (guess_) break;
            record_.play(move);
        }
        record_.goTo(0);
        board_.flipped = game.side == Color::Black;
        board_.cursor = board_.flipped ? 52 : 12;
        for (std::size_t ply = static_cast<std::size_t>(game.from); ply < moves_.size(); ++ply) total_ += mine(ply);
    }

    const GameRecord* record() const override { return &record_; }

    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) {
            if (input.direct || !board_.cancel()) app.leave("Quitter la partie ?");
            return;
        }
        if (input.action == Action::Y && !guessing()) board_.flipped = !board_.flipped;
        const bool go = input.action == Action::Confirm || (input.tapped && app.hit(input.x, input.y) == NextZone);
        if (!guess_) watch(app, input, go);
        else play(app, input, go);
        board_.show(app, record_);
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const FamousPlayer& player = playerOf(game_);
        share(330);
        board_.draw(app, guessing());
        const std::size_t ply = record_.view();
        const bool over = ply == moves_.size(), refused = guessing() && tries_ > 0;
        // Le champion dit son coup ; pendant qu'on cherche, il attend.
        const std::string word = refused ? upper(tr("Non !")) : guessing() ? "?" : ply == 0 ? upper(shortName(player.name)) : app.san(record_.sans()[ply - 1]);
        stage(app, sceneOf(270), refused ? ink::Red : groundOf(app, player.key), std::string("bot/") + player.key, word);

        below(app, 270);
        const SDL_Color ink = panel(app, 270);
        const int width = app.gfx.middle(player.name, PanelLeft, tall() ? 296 : 304, tall() ? 38 : 44, ink, Align::Left, Title, 300);
        if (!tall()) app.gfx.middle(game_.event, PanelRight, 298, 17, t.soft, Align::Right, Plain, PanelWidth - width - 20);
        app.gfx.middle(say("contre {0}", {game_.opponent}), PanelRight, tall() ? 298 : 320, tall() ? 18 : 16, t.soft, Align::Right, Plain, PanelWidth - width - 20);
        const int note = noteBefore(ply);
        const int used = app.gfx.paragraph(note == 0 ? game_.story : game_.noteAt(note), PanelLeft, tall() ? 322 : 342, PanelWidth, 19, ink, tall() ? KeysTop - 100 - 322 : 104);

        std::string line1, line2;
        if (over) {
            line1 = guess_ ? say("{0} sur {1} trouvés du premier coup", {std::to_string(found_), std::to_string(total_)}) : tr("Fin de la partie");
            line2 = guess_ ? "A pour rejouer" : "A pour deviner les coups à votre tour";
        } else if (!guess_) {
            line1 = say("Coup {0} sur {1}", {std::to_string(ply), std::to_string(moves_.size())});
            line2 = "A pour le coup suivant";
        } else if (!guessing()) {
            line1 = paused_ ? "A pour continuer" : ply < static_cast<std::size_t>(game_.from) ? "Le début de la partie..." : "L'adversaire répond...";
            line2 = score();
        } else {
            line1 = refused ? "Ce n'est pas le coup joué, réessayez" : say("Quel coup joue {0} ?", {player.name});
            line2 = board_.hint >= 0 ? tr("Jouez la pièce en vert") : score();
        }
        const int top = tall() ? KeysTop - 94 : std::max(424, 350 + used);
        strip(app, top, line1, line2, refused ? ink::Red : over ? t.accent : t.raised);
        if (!guessing()) app.zone({PanelLeft, top, PanelWidth, 76}, NextZone);
        if (tall()) moves_list_.view = {0, 326 + used, ScreenWidth, std::min(52, top - 330 - used)};
        else moves_list_.view = {PanelLeft - 12, top + 84, PanelWidth + 24, 608 - top - 84};
        moves_list_.draw(app, record_);
        app.gfx.fill({PanelLeft, KeysTop - (tall() ? 13 : 18), PanelWidth, 8}, t.raised);
        app.gfx.fill({PanelLeft, KeysTop - (tall() ? 13 : 18), static_cast<int>(PanelWidth * ply / std::max<std::size_t>(1, moves_.size())), 8}, t.accent);
        std::vector<Hint> commands;
        if (guessing()) commands = {{Action::X, "Indice"}, {Action::Minus, "Voir le coup"}};
        else commands = {{Action::Confirm, over ? (guess_ ? "Rejouer" : "Deviner") : "Suivant"}, {Action::Y, "Retourner"}};
        if (!guess_ || over) commands.insert(commands.begin() + 1, {{Action::L, "Reculer"}, {Action::R, "Avancer"}});
        commands.push_back({Action::Back, "Quitter"});
        keys(app, commands, !guessing());
    }

private:
    static constexpr int NextZone = 700;

    bool mine(std::size_t ply) const { return (ply % 2 == 0) == (game_.side == Color::White); }
    bool finished() const { return record_.size() == moves_.size(); }
    bool guessing() const { return guess_ && !finished() && !paused_ && record_.size() >= static_cast<std::size_t>(game_.from) && mine(record_.size()); }

    // Le dernier commentaire atteint ; 0 : encore l'histoire.
    int noteBefore(std::size_t ply) const {
        int last = 0;
        for (const FamousGame::Note& note : game_.notes) if (note.ply <= static_cast<int>(ply)) last = note.ply;
        return last;
    }

    std::string score() const {
        return done_ == 0 ? say("{0} à trouver", {plural(total_, "coup", "coups")})
                          : say("Du premier coup : {0} sur {1}", {std::to_string(found_), std::to_string(done_)});
    }

    void watch(App& app, const Input& input, bool go) {
        if (go && record_.atEnd()) return app.replace(std::make_unique<FamousGameScreen>(game_, true));
        if (go) record_.next();
        else if (!browse(record_, input.action)) {
            if (const auto ply = moves_list_.update(app, input, record_)) record_.goTo(*ply);
        }
    }

    void play(App& app, const Input& input, bool go) {
        if (finished()) {
            if (go) return app.replace(std::make_unique<FamousGameScreen>(game_, true));
            if (browse(record_, input.action)) return;
            if (const auto ply = moves_list_.update(app, input, record_)) record_.goTo(*ply);
            return;
        }
        if (turnAt_ == 0) turnAt_ = app.now();
        if (paused_) {
            if (go) {
                paused_ = false;
                turnAt_ = app.now();
            }
            return;
        }
        if (!guessing()) {
            // Le début défile vite, A l'accélère encore ; ensuite, laisser voir chaque réponse.
            const bool opening = record_.size() < static_cast<std::size_t>(game_.from);
            if (app.now() - turnAt_ > (record_.size() == 0 ? 2200U : opening ? 380U : 650U) || (go && opening)) advance(app);
            return;
        }
        if (input.action == Action::X) {
            const int from = moves_[record_.size()].from;
            if (board_.hint != from) app.audio.play("indice");
            board_.hint = from;
            missed_ = true;
            return;
        }
        if (input.action == Action::Minus) {
            missed_ = true;
            return answered(app);
        }
        if (board_.wrong >= 0 && app.now() - wrongAt_ > 700) board_.wrong = -1;
        const auto move = board_.update(app, input, true);
        if (!move) return;
        if (*move == moves_[record_.size()]) return answered(app);
        missed_ = true;
        wrongAt_ = app.now();
        board_.reject(app, *move);
        app.audio.play("faux"), app.feel(App::Mood::Sorry);
        if (++tries_ >= 2) board_.hint = moves_[record_.size()].from;
    }

    void answered(App& app) {
        ++done_;
        found_ += !missed_;
        if (!missed_) app.audio.play("juste", 0.7F, 1, 200);
        missed_ = false;
        tries_ = 0;
        board_.cancel();
        board_.hint = board_.wrong = -1;
        advance(app);
        // Le temps de lire le commentaire.
        paused_ = !finished() && game_.noteAt(static_cast<int>(record_.size())) != nullptr;
        if (finished()) finish(app);
    }

    void advance(App& app) {
        record_.play(moves_[record_.size()]);
        turnAt_ = app.now();
        if (finished()) finish(app);
    }

    void finish(App& app) {
        if (saved_) return;
        saved_ = true;
        const int percent = total_ == 0 ? 0 : found_ * 100 / total_;
        const int before = bestOf(app, game_);
        if (percent <= before) return;
        app.settings.famousBest[game_.player] = percent;
        app.settings.save();
        app.audio.play("niveau", 1, 1, 400);
        if (before >= 0) app.announce({tr("Nouveau record !")});
    }

    const FamousGame& game_;
    bool guess_;
    std::vector<chess::Move> moves_;
    GameRecord record_;
    BoardView board_;
    MoveList moves_list_;
    int total_ = 0, done_ = 0, found_ = 0, tries_ = 0;
    bool missed_ = false, paused_ = false, saved_ = false;
    Uint32 turnAt_ = 0, wrongAt_ = 0;
};

class FamousGamesScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        if (input.action == Action::X) return app.push(std::make_unique<FamousGameScreen>(*famousGameOf(famousPlayers()[focus_.id].key), true));
        if (tall()) sheet_.update(input);
        const int chosen = focus_.update(app, input);
        if (chosen >= 0) openFamousGame(app, *famousGameOf(famousPlayers()[chosen].key));
    }

    void draw(App& app) override {
        if (tall()) title(app, "Parties célèbres");
        else header(app, "Parties célèbres", "Regardez-les commentées, ou devinez les coups des grands joueurs");
        const int from = tall() ? sheet_.begin(app) : 0;
        const auto& players = famousPlayers();
        for (int i = 0; i < static_cast<int>(players.size()); ++i) {
            const FamousGame& game = *famousGameOf(players[i].key);
            const int column = i % 4, row = i / 4;
            const SDL_Rect rect = tall() ? SDL_Rect{16, from + i * 118, 528, 110} : SDL_Rect{26 + column * 309, 104 + row * 140, 301, 132};
            const bool focused = focus_.id == i && !tall();
            const SDL_Color ink = choice(app, rect, focused);
            avatar(app, players[i].key, {rect.x, rect.y, 104, rect.h}, focused ? ink::Cream : (tall() ? i : row + column) % 2 == 0 ? app.theme().stage : mix(app.theme().dark, ink::Cream, 0.4F));
            const int x = rect.x + (tall() ? 122 : 116), width = tall() ? 390 : 175, best = bestOf(app, game);
            int used = 19 + app.gfx.paragraph(players[i].name, x, rect.y + 14, width, 30, ink, 58, Align::Left, Title);
            used += app.gfx.paragraph(say("contre {0}", {game.opponent}), x, rect.y + used, width, 16, ink, 44);
            app.gfx.paragraph(game.event, x, rect.y + used, best < 0 ? width : width - 48, 16, ink, rect.h - 4 - used);
            if (best >= 0) app.gfx.middle(percent(best), rect.x + rect.w - 10, rect.y + 10 + used, 16, ink, Align::Right, Bold);
            app.zone(rect, i);
        }
        if (tall()) {
            sheet_.end(app, from + static_cast<int>(players.size()) * 118);
            backButton(app);
            return;
        }
        footer(app, {{Action::Confirm, "Ouvrir"}, {Action::X, "Deviner les coups"}, {Action::Back, "Retour"}});
    }

private:
    Focus focus_;
    Sheet sheet_;
};

}  // namespace

void openFamousGame(App& app, const FamousGame& game) {
    app.ask(tall() ? tr(playerOf(game).name) : say("{0} contre {1}", {playerOf(game).name, game.opponent}), tall() ? say("Contre {0}", {game.opponent}) + ". " + tr(game.story) : tr(game.story), {"Regarder la partie", "Deviner ses coups"},
            [&app, &game](int choice) { app.push(std::make_unique<FamousGameScreen>(game, choice == 1)); });
}

std::unique_ptr<Screen> makeFamousGamesScreen() { return std::make_unique<FamousGamesScreen>(); }
