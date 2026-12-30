// Bilan d'une partie : précision, jugement de chaque coup, explications et reprise des erreurs.
#include "board_view.hpp"
#include "live_review.hpp"
#include "review.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

using chess::Color;

class ReviewScreen : public Screen {
public:
    explicit ReviewScreen(ReviewSetup setup) : setup_(std::move(setup)), record_(setup_.record) {
        board_.flipped = setup_.flipped;
        record_.goTo(0);
        moves_.badge = [this](std::size_t index) -> const char* {
            return qualityInfo(review_->moves()[index].quality).key;
        };
        tried_.badge = [this](std::size_t index) -> const char* {
            const ReviewedMove* move = live_ ? live_->move(index) : nullptr;
            return move == nullptr ? nullptr : qualityInfo(move->quality).key;
        };
    }

    const GameRecord* record() const override { return line_ ? line_.get() : &record_; }

    void update(App& app, const Input& input) override {
        if (!review_) review_ = std::make_unique<GameReview>(record_, app.openings);
        if (!ready_) {
            if (input.action == Action::Back) return app.pop();
            advance(app);
            return;
        }
        if (input.action == Action::Plus) return app.leave("Quitter le bilan ?");
        if (summary_) {
            if (input.action == Action::Back) return app.leave("Quitter le bilan ?");
            if (graphTouched(input)) summary_ = false;
            else if (input.action == Action::Confirm || (input.tapped && app.hit(input.x, input.y) == 1)) {
                summary_ = false;
                record_.goTo(0);
            }
            board_.reset();
            return;
        }
        if (line_) return updateLine(app, input);
        if (input.action == Action::Back) {
            if (!input.direct && board_.cancel()) return;
            summary_ = true;
            return;
        }
        if (input.action == Action::Y) board_.flipped = !board_.flipped;
        if (input.action == Action::X) showBest_ = !showBest_;
        if (input.action == Action::Minus || (input.tapped && app.hit(input.x, input.y) == 2)) return another(app);
        Action action = input.action;
        if (action == Action::Left) action = Action::L;
        if (action == Action::Right || action == Action::Confirm) action = Action::R;
        if (action == Action::Up) jump(app, -1);
        if (action == Action::Down) jump(app, 1);
        browse(record_, action);
        graphTouched(input);
        if (const auto ply = moves_.update(app, input, record_)) record_.goTo(*ply);
        // Une pièce se déplace pour voir une autre suite. Ailleurs, toucher la moitié droite avance, la gauche recule.
        const bool held = board_.holding();
        if (const auto move = board_.update(app, input, true, false)) {
            if (!record_.atEnd() && *move == record_.moves()[record_.view()]) record_.next();
            else {
                branch(app, record_.view());
                return playLine(app, *move);
            }
        }
        const SDL_Point point{input.x, input.y};
        if (input.tapped && !held && !board_.holding() && SDL_PointInRect(&point, &board_.rect)) {
            browse(record_, input.x > board_.rect.x + board_.rect.w / 2 ? Action::R : Action::L);
        }
        refresh(app);
    }

    void draw(App& app) override {
        if (!ready_) return waiting(app, "Analyse des coups...", steady_.shown());
        if (summary_) return drawSummary(app);
        if (line_) return drawLine(app);
        drawMoves(app);
    }

private:
    void advance(App& app) {
        const float shown = steady_.follow(review_->progress(), 1.0 / static_cast<double>(record_.size() + 1), app.now(), app.motion.still);
        const int tooth = static_cast<int>(shown * 10);
        if (tooth > teeth_ && tooth < 10) app.audio.play("dent", 1, 1 + tooth * 0.05F);
        teeth_ = tooth;
        if (shown < 1 || !review_->ready()) return;
        ready_ = true;
        finished(app);
    }

    // Analyse terminée : la précision va dans l'historique, les erreurs dans les révisions.
    void finished(App& app) {
        app.audio.play("juste");
        revealAt_ = app.now();
        const FinishedGame* game = app.history.find(setup_.game);
        if (game != nullptr && !game->reviewed()) learnFrom(app, *game, record_, review_->verdict());
        if (setup_.game > 0) app.history.reviewed(setup_.game, review_->side(Color::White).accuracy, review_->side(Color::Black).accuracy);
        if (!setup_.mine) return;
        const int added = app.revisions.collect(record_, review_->verdict(), *setup_.mine, setup_.opponent, setup_.date);
        if (added > 0) app.announce({say("{0} dans « Mes erreurs »", {plural(added, "position à revoir", "positions à revoir")})});
    }

    const ReviewedMove* current() const {
        return record_.view() == 0 ? nullptr : &review_->moves()[record_.view() - 1];
    }

    void refresh(App& app) {
        const ReviewedMove* move = current();
        board_.badge = move == nullptr ? "" : qualityInfo(move->quality).key;
        board_.show(app, record_);
        board_.arrow.reset();
        // La flèche part de la position d'avant : elle montre ce qu'il fallait jouer.
        if (showBest_ && move != nullptr && move->best && move->quality != Quality::Theory && !(*move->best == record_.moves()[record_.view() - 1])) board_.arrow = move->best;
        // Après une erreur, la réponse de l'adversaire, en rouge : c'est d'elle que parle l'explication.
        board_.threat.reset();
        if (showBest_ && move != nullptr && isError(move->quality) && move->quality != Quality::Miss) board_.threat = review_->verdict().evaluations[record_.view()].best;
    }

    // Moments importants : erreurs et très bons coups.
    void jump(App& app, int direction) {
        const auto& all = review_->moves();
        for (int i = static_cast<int>(record_.view()) - 1 + direction; i >= 0 && i < static_cast<int>(all.size()); i += direction) {
            const Quality quality = all[i].quality;
            if (quality == Quality::Brilliant || quality == Quality::Great || (isError(quality) && quality != Quality::Inaccuracy)) {
                record_.goTo(static_cast<std::size_t>(i) + 1);
                return;
            }
        }
        app.toast(direction > 0 ? "Aucun moment clé après celui-ci" : "Aucun moment clé avant celui-ci");
    }

    // --- Et si... : un autre coup que celui de la partie, et Stockfish répond.
    // Repart d'avant le coup affiché ; de la position de départ, il n'y a rien avant.
    void another(App& app) {
        const std::size_t ply = record_.view() == 0 ? 0 : record_.view() - 1;
        if (chess::legalMoves(record_.at(ply)).size() < 2) return app.toast("Il n'y avait pas d'autre choix.");
        branch(app, ply);
    }

    void branch(App& app, std::size_t ply) {
        from_ = ply;
        line_ = std::make_unique<GameRecord>(record_.at(ply));
        live_ = std::make_unique<LiveReview>();
        mine_ = line_->last().sideToMove;
        tried_.offset = 0;
        askedHint_ = false;
        board_.cancel();
        board_.badge.clear();
        board_.arrow.reset();
        board_.hint = -1;
        if (const auto best = wanted()) board_.cursor = best->from ^ 8;
        board_.reset();
        board_.show(app, *line_);
    }

    // Le meilleur coup au départ de la suite, si celui de la partie était une erreur : c'est lui qu'il faut trouver.
    std::optional<chess::Move> wanted() const {
        if (from_ >= review_->moves().size() || !isError(review_->moves()[from_].quality)) return std::nullopt;
        return review_->moves()[from_].best;
    }

    void playLine(App& app, const chess::Move& move) {
        if (line_->size() == 0 && wanted() && move == *wanted()) app.audio.play("juste", 1, 1, 260);
        line_->play(move);
        playedAt_ = app.now();
        askedHint_ = false;
        board_.hint = -1;
        board_.arrow.reset();
        board_.show(app, *line_);
    }

    void updateLine(App& app, const Input& input) {
        if (input.action == Action::Back) {
            if (!input.direct && board_.cancel()) return;
            line_.reset();
            live_.reset();
            board_.cancel();
            board_.reset();
            board_.hint = -1;
            return refresh(app);
        }
        live_->update(*line_, app.openings, false);
        const bool over = line_->status().result != chess::Result::Ongoing, turn = line_->last().sideToMove == mine_;
        if (input.action == Action::Y) board_.flipped = !board_.flipped;
        if ((input.action == Action::Minus || input.action == Action::L) && line_->size() > 0) {
            // Son dernier coup, et la réponse avec.
            line_->undo();
            if (line_->last().sideToMove != mine_) line_->undo();
            app.audio.play("annule", Quiet);
            board_.cancel();
            board_.hint = -1;
            board_.arrow.reset();
            askedHint_ = false;
        } else if (input.action == Action::X && turn && !over) {
            // La pièce d'abord, puis la flèche du meilleur coup au deuxième appui.
            if (board_.hint >= 0 && !board_.arrow) board_.arrow = hinted_, app.audio.play("indice");
            askedHint_ = true;
        }
        const Evaluation* now = live_->position(line_->size());
        if (askedHint_ && turn && board_.hint < 0) {
            const std::optional<chess::Move> best = line_->size() == 0 && from_ < review_->moves().size() ? review_->moves()[from_].best : now != nullptr ? now->best : std::nullopt;
            if (best) hinted_ = *best, board_.hint = best->from, app.audio.play("indice");
        }
        if (const auto move = board_.update(app, input, turn && !over)) return playLine(app, *move);
        if (!turn && !over && now != nullptr && now->best && app.now() - playedAt_ > 1100 && !board_.animating(app)) line_->play(*now->best);
        board_.show(app, *line_);
        const auto judged = myLast();
        const ReviewedMove* move = judged ? live_->move(*judged) : nullptr;
        board_.badge = move != nullptr && line_->size() == *judged + 1 ? qualityInfo(move->quality).key : "";
    }

    // Le rang de son dernier coup dans la suite essayée.
    std::optional<std::size_t> myLast() const {
        for (std::size_t i = line_->size(); i-- > 0;) if (line_->at(i).sideToMove == mine_) return i;
        return std::nullopt;
    }

    void drawLine(App& app) {
        const Theme& t = app.theme();
        const bool over = line_->status().result != chess::Result::Ongoing, turn = line_->last().sideToMove == mine_;
        board_.draw(app, turn && !over);
        const SDL_Rect scene = sceneOf(276);
        const auto last = myLast();
        const ReviewedMove* move = last ? live_->move(*last) : nullptr;
        if (move != nullptr) verdict(app, scene, move->quality);
        else stage(app, scene, app.theme().stage, last ? "court/bas" : "court/dou", upper(tr(last ? "Hum..." : "Et si...")), last ? Jaw::Flat : Jaw::Grin);
        below(app, 276);
        const SDL_Color ink = panel(app, 290);
        const Evaluation* now = nullptr;
        for (std::size_t ply = line_->size() + 1; ply-- > 0 && now == nullptr;) now = live_->position(ply);
        const int score = now != nullptr ? now->score : review_->scoreAt(from_);
        evalBar(app, 276, shown_, winChance(score));
        const bool packed = tight(276);
        const std::string played = from_ < record_.size() ? app.san(record_.sans()[from_]) : std::string{};
        app.gfx.middle(over ? endText(line_->status()) : turn ? (last ? tr("À vous de jouer") : wanted() ? say("Trouvez mieux que {0}", {played}) : tr("Jouez un autre coup")) : tr("L'adversaire répond..."),
                       PanelLeft, 324, 36, t.accent, Align::Left, Title, PanelWidth);
        const std::string text = board_.arrow ? say("Meilleur : {0}", {app.san(chess::toSan(line_->last(), hinted_))}) : board_.hint >= 0 ? tr("Jouez la pièce en vert") : move != nullptr ? tr(move->comment) : last ? tr("Stockfish regarde votre coup...")
                               : tr("Stockfish répondra comme l'adversaire : vous verrez ce que la partie serait devenue.");
        int y = 352 + app.gfx.paragraph(text, PanelLeft, 348, PanelWidth, 20, ink, 54);
        // Les deux évaluations, l'une à côté de l'autre.
        if (from_ < record_.size() && last && !packed) {
            const int half = (PanelWidth - 8) / 2;
            const std::string labels[2] = {say("Dans la partie, {0}", {played}), say("Ici, {0}", {app.san(line_->sans()[0])})};
            const std::string scores[2] = {scoreText(review_->scoreAt(from_ + 1)), now != nullptr && live_->position(line_->size()) != nullptr ? scoreText(score) : "..."};
            for (int i = 0; i < 2; ++i) {
                const SDL_Rect box{PanelLeft + i * (half + 8), y + 6, half, 58};
                const SDL_Color word = tile(app, box, i == 0 ? t.raised : t.accent);
                app.gfx.middle(labels[i], box.x + 14, box.y + 29, 18, word, Align::Left, Bold, half - 112);
                app.gfx.middle(scores[i], box.x + box.w - 14, box.y + 29, 34, word, Align::Right, Title, 84);
            }
            y += 70;
        }
        tried_.view = {PanelLeft - 12, y, PanelWidth + 24, KeysTop - 6 - y};
        tried_.draw(app, *line_);
        keys(app, {{Action::X, board_.hint >= 0 ? "Montrer" : "Indice"}, {Action::Minus, "Annuler"}, {Action::Y, "Retourner"}, {Action::Back, "La partie"}});
    }

    // --- Dessin
    // keys : le haut de la barre, vu du dessin (KeysTop) ou de l'écran (place.keys).
    SDL_Rect graph(int keys) const {
        if (tall()) {
            if (summary_) return {0, bottomButtonTop() - 174, ScreenWidth, 104};
            const int height = place.keys - place.board.y - place.board.h < 256 ? 44 : 62;
            return {0, keys - height, ScreenWidth, height};
        }
        return summary_ ? SDL_Rect{0, 498, ScreenWidth, 108} : SDL_Rect{SidePanel.x, 540, SidePanel.w, KeysTop - 540};
    }

    bool graphTouched(const Input& input) {
        const SDL_Rect area = graph(place.keys);
        const SDL_Point point{input.x, input.y};
        if (!(input.tapped || (input.held && !summary_)) || !SDL_PointInRect(&point, &area) || record_.size() == 0) return false;
        const double part = static_cast<double>(input.x - area.x) / area.w;
        record_.goTo(static_cast<std::size_t>(std::lround(part * static_cast<double>(record_.size()))));
        return true;
    }

    void drawGraph(App& app) {
        const Theme& t = app.theme();
        const SDL_Rect area = graph(KeysTop);
        app.gfx.fill(area, summary_ ? t.deep : t.raisedToo);
        SDL_Rect traced = area;
        if (summary_) traced.w = std::max(1, static_cast<int>(area.w * revealed(app, 0.3F, 1.2F)));
        const Gfx::Clipped drawnSoFar(app.gfx, traced);
        const int count = static_cast<int>(record_.size());
        const auto height = [&](int ply) { return winChance(review_->scoreAt(static_cast<std::size_t>(ply))) / 100 * (area.h - 20) + 10; };
        const auto xOf = [&](int ply) { return area.x + 14 + (area.w - 28) * static_cast<float>(ply) / std::max(1, count); };
        for (int x = 0; x < area.w; ++x) {  // part des Blancs, en clair
            const double at = std::clamp(static_cast<double>(x - 14) / (area.w - 28), 0.0, 1.0) * count;
            const int left = std::min(count, static_cast<int>(at)), right = std::min(count, left + 1);
            const int h = static_cast<int>(height(left) + (height(right) - height(left)) * (at - left));
            app.gfx.fill({area.x + x, area.y + area.h - h, 1, h}, ink::Cream);
        }
        for (int x = 4; x < area.w; x += 12) app.gfx.fill({area.x + x, area.y + area.h / 2 - 1, 4, 3}, ink::Red);
        if (!summary_) app.gfx.fill({static_cast<int>(xOf(static_cast<int>(record_.view()))) - 3, area.y, 6, area.h}, t.accent);
        for (int i = 0; i < count; ++i) {
            const Quality quality = review_->moves()[static_cast<std::size_t>(i)].quality;
            if (quality != Quality::Brilliant && quality != Quality::Great && quality != Quality::Blunder &&
                quality != Quality::Mistake && quality != Quality::Miss) continue;
            const QualityInfo& info = qualityInfo(quality);
            const int x = static_cast<int>(xOf(i + 1)), y = area.y + area.h - static_cast<int>(height(i + 1)), radius = summary_ ? 9 : 7;
            app.gfx.circle(x, y, radius, ink::Cream);
            app.gfx.circle(x, y, radius - 2, {info.r, info.g, info.b, 255});
        }
    }

    // Le bilan se dévoile à la fin de l'analyse : la précision monte, les pastilles tombent une à une, la courbe se trace.
    float revealed(const App& app, float from, float length) const {
        return app.motion.still || revealAt_ == 0 ? 1 : Motion::ease(((app.now() - revealAt_) / 1000.0F - from) / length);
    }
    // La précision affichée, en nombres entiers tant qu'elle monte.
    std::string climbing(const App& app, double accuracy) const {
        const float part = revealed(app, 0.1F, 1);
        return decimal(part >= 1 ? accuracy : std::floor(accuracy * part));
    }

    // Chaque camp a son chat, qui dit sa précision.
    void drawPlayer(App& app, int x, Color color) {
        const Theme& t = app.theme();
        const bool white = color == Color::White;
        const ReviewSetup::Player& player = white ? setup_.white : setup_.black;
        const double accuracy = review_->side(color).accuracy;
        const Jaw jaw = accuracy >= 75 ? Jaw::Grin : accuracy >= 50 ? Jaw::Flat : Jaw::Pout;
        const SDL_Rect area{x, 0, 340, 498}, name{x, 434, 340, 56};
        app.gfx.clip(&area);
        const float scale = 340 / 236.0F;
        talkingCat(app, white ? (accuracy >= 75 ? "blanc/fier" : "blanc/vus") : accuracy >= 75 ? "noir/vus" : "noir/base", x + 18 * scale, -6 * scale, scale, t.back, {climbing(app, accuracy), jaw});
        app.gfx.clip(nullptr);
        const SDL_Color ink = tile(app, name, white ? ink::Cream : t.deep);
        const std::string rating = player.detail.empty() ? std::string{} : ", " + tr(player.detail);
        app.gfx.middle(shortName(tr(player.name)) + rating, x + 170, name.y + 28, 44, ink, Align::Center, Title, 310);
    }

    // Chacun son chat et sa précision en haut, les coups par catégorie, la courbe, puis le bouton.
    void drawTallSummary(App& app) {
        const Theme& t = app.theme();
        const SideReview& white = review_->side(Color::White);
        const SideReview& black = review_->side(Color::Black);
        const SDL_Rect curve = graph(KeysTop);
        std::vector<int> rows;
        for (int i = 0; i < 10; ++i) if (white.count[i] + black.count[i] > 0) rows.push_back(i);
        const int count = static_cast<int>(rows.size()), head = SafeTop + 78, space = curve.y - 12 - head;
        const int step = std::clamp((space - 260) / std::max(1, count), 27, 56), table = step * count + 16, cats = std::clamp(space - table - 12, 130, 390);
        const int from = backButton(app, "Quitter") + 14;
        app.gfx.middle("Bilan de la partie", from, backTop() + 32, 44, t.onBack, Align::Left, Title, ScreenWidth - 16 - from);
        for (int i = 0; i < 2; ++i) {
            const Color color = i == 0 ? Color::White : Color::Black;
            const ReviewSetup::Player& player = i == 0 ? setup_.white : setup_.black;
            const double accuracy = review_->side(color).accuracy;
            const Jaw jaw = accuracy >= 75 ? Jaw::Grin : accuracy >= 50 ? Jaw::Flat : Jaw::Pout;
            const int half = ScreenWidth / 2;
            const SDL_Rect area{i * half, head, half, cats - 46}, name{i * half, head + cats - 46, half, 46};
            const float scale = std::min(half / 236.0F, (area.h + 2) / 290.0F);  // la tête entière : la précision est dans la bouche
            {
                const Gfx::Clipped clipped(app.gfx, area);
                talkingCat(app, i == 0 ? (accuracy >= 75 ? "blanc/fier" : "blanc/vus") : accuracy >= 75 ? "noir/vus" : "noir/base", area.x + half / 2.0F - 100 * scale, area.y - 2 * scale, scale, t.back, {climbing(app, accuracy), jaw});
            }
            const SDL_Color ink = tile(app, name, i == 0 ? ink::Cream : t.deep);
            app.gfx.middle(shortName(tr(player.name)) + (player.detail.empty() ? "" : ", " + tr(player.detail)), name.x + half / 2, name.y + 23, 32, ink, Align::Center, Title, half - 20);
        }
        const SDL_Rect box{0, head + cats, ScreenWidth, curve.y - head - cats};
        const SDL_Color ink = tile(app, box, t.card);
        // Avec peu de coups, il reste la place de rappeler comment la partie s'est finie.
        const int told = !setup_.outcome.empty() && box.h - step * count > 80 ? 56 : 0;
        if (told > 0) app.gfx.middle(setup_.outcome, ScreenWidth / 2, box.y + 38, 21, ink, Align::Center, Bold, ScreenWidth - 60);
        for (int k = 0; k < count; ++k) {
            const QualityInfo& info = qualityInfo(static_cast<Quality>(rows[static_cast<std::size_t>(k)]));
            const int y = box.y + told + (box.h - told - step * count) / 2 + step * k + step / 2, size = std::min(32, step - 2);
            const SDL_Color color{info.r, info.g, info.b, 255};
            const auto number = [&](int value, int x) { app.gfx.middle(std::to_string(value), x, y, std::min(34, step), value > 0 ? color : withAlpha(ink, 70), Align::Center); };
            number(white.count[rows[static_cast<std::size_t>(k)]], 52);
            number(black.count[rows[static_cast<std::size_t>(k)]], ScreenWidth - 52);
            const int drop = static_cast<int>(std::lround(26 * (1 - revealed(app, 0.35F + k * 0.07F, 0.22F)))), grown = std::max(2, static_cast<int>(size * revealed(app, 0.35F + k * 0.07F, 0.22F)));
            medal(app, info.key, {190 + (size - grown) / 2, y - grown / 2 - drop, grown, grown});
            app.gfx.middle(info.name, 190 + size + 14, y, 21, ink, Align::Left, Bold, 220);
        }
        drawGraph(app);
        static const char* names[3] = {"Ouverture", "Milieu", "Finale"};
        for (int p = 0; p < 3; ++p) {
            const int x = p * ScreenWidth / 3, w = ScreenWidth / 3, y = curve.y + curve.h;
            app.gfx.middle(names[p], x + w / 2, y + 19, 18, t.onBack, Align::Center, Bold, w - 10);
            for (int c = 0; c < 2; ++c) {
                const double value = (c == 0 ? white : black).phase[p];
                const int at = x + w / 2 + (c == 0 ? -44 : 26);
                app.gfx.circle(at - 14, y + 48, 7, c == 0 ? ink::Cream : ink::Night);
                app.gfx.middle(value < 0 ? "−" : std::to_string(static_cast<int>(std::lround(value))), at, y + 48, 30, t.onBack, Align::Left, Title, 50);
            }
        }
        bottomButton(app, "Revoir les coups", 1);
    }

    void drawSummary(App& app) {
        if (tall()) return drawTallSummary(app);
        const Theme& t = app.theme();
        app.gfx.middle("Bilan de la partie", 640, 42, 60, t.onBack, Align::Center, Title, 580);
        app.gfx.middle(setup_.outcome, 640, 90, 18, t.onBack, Align::Center, Plain, 580);
        drawPlayer(app, 0, Color::White);
        drawPlayer(app, 940, Color::Black);

        // Nombre de coups par catégorie, Blancs à gauche et Noirs à droite.
        const SideReview& white = review_->side(Color::White);
        const SideReview& black = review_->side(Color::Black);
        const SDL_Rect table{368, 112, 544, 376};
        const SDL_Color ink = tile(app, table, t.card);
        std::vector<int> rows;
        for (int i = 0; i < 10; ++i) if (white.count[i] + black.count[i] > 0) rows.push_back(i);
        const int step = std::min(56, (table.h - 16) / std::max(1, static_cast<int>(rows.size())));
        for (std::size_t k = 0; k < rows.size(); ++k) {
            const QualityInfo& info = qualityInfo(static_cast<Quality>(rows[k]));
            const int y = table.y + (table.h - step * static_cast<int>(rows.size())) / 2 + step * static_cast<int>(k) + step / 2;
            const SDL_Color color{info.r, info.g, info.b, 255};
            const auto number = [&](int count, int x) { app.gfx.middle(std::to_string(count), x, y, 38, count > 0 ? color : withAlpha(ink, 70), Align::Center); };
            number(white.count[rows[k]], table.x + 40);
            number(black.count[rows[k]], table.x + table.w - 40);
            const float fallen = revealed(app, 0.35F + k * 0.07F, 0.22F);
            const int grown = std::max(2, static_cast<int>(31 * fallen));
            medal(app, info.key, {table.x + 183 - grown / 2, y - grown / 2 - static_cast<int>(std::lround(26 * (1 - fallen))), grown, grown});
            app.gfx.middle(info.name, table.x + 212, y, 21, ink, Align::Left, Bold, 250);
        }
        drawGraph(app);
        static const char* names[3] = {"Ouverture", "Milieu", "Finale"};
        const SDL_Color ground = mix(t.back, {0, 0, 0, 255}, 0.12F);
        for (int p = 0; p < 3; ++p) {
            const SDL_Rect rect{26 + p * 246, 614, 238, 52};
            const SDL_Color word = tile(app, rect, ground);
            app.gfx.middle(names[p], rect.x + 14, rect.y + 26, 19, word, Align::Left, Bold, 108);
            for (int c = 0; c < 2; ++c) {
                const double value = (c == 0 ? white : black).phase[p];
                const int x = rect.x + 156 + c * 58;
                app.gfx.circle(x - 28, rect.y + 26, 7, ink::Cream);
                if (c == 1) app.gfx.circle(x - 28, rect.y + 26, 5, ink::Night);
                app.gfx.middle(value < 0 ? "−" : std::to_string(static_cast<int>(std::lround(value))), x, rect.y + 26, 28, word, Align::Center, Title, 42);
            }
        }
        const SDL_Rect go{768, 614, 486, 52};
        const SDL_Color word = tile(app, go, t.accent);
        app.gfx.middle("Revoir les coups", go.x + 20, go.y + 26, 40, word, Align::Left, Title, 390);
        key(app, "A", go.x + go.w - 36, go.y + 26, 17, t.deep, t.onDeep);
        app.zone(go, 1);
        footer(app, {{Action::Confirm, "Revoir les coups"}, {Action::Back, "Quitter"}});
    }

    void drawMoves(App& app) {
        const Theme& t = app.theme();
        board_.draw(app, false);
        const ReviewedMove* move = current();
        const SDL_Rect scene = sceneOf(276);
        if (move == nullptr) {
            stage(app, scene, app.theme().stage, "court/vus", upper(tr("Départ")));
        } else {
            verdict(app, scene, move->quality);
            const QualityInfo& info = qualityInfo(move->quality);
            const bool right = shallow();
            app.gfx.middle(scoreText(move->after), right ? scene.x + scene.w - 20 : scene.x + 20, tall() ? scene.h - 34 : 44, 52, inkOn(app, {info.r, info.g, info.b, 255}), right ? Align::Right : Align::Left, Title, 140);
        }
        below(app, 276);
        const SDL_Color ink = panel(app, 290);
        const bool packed = tight(276);
        evalBar(app, 276, shown_, winChance(review_->scoreAt(record_.view())));
        int y = 304;
        if (move == nullptr) {
            app.gfx.middle("Position de départ", PanelLeft, 324, 36, t.accent, Align::Left, Title, PanelWidth);
            y = 352 + app.gfx.paragraph(Web ? "Touchez l'échiquier pour avancer, ou déplacez une pièce pour essayer un autre coup." : "Avancez coup par coup, ou sautez d'un moment clé à l'autre avec haut et bas.", PanelLeft, 348, PanelWidth, 20, ink, 52);
        } else {
            if (tall()) y -= 6;
            y += app.gfx.paragraph(move->comment, PanelLeft, y, PanelWidth, 20, ink, packed ? 54 : 78) + 6;
            const bool other = move->best && !(*move->best == record_.moves()[record_.view() - 1]) && move->quality != Quality::Theory;
            const bool choice = move->quality != Quality::Forced;
            const int high = !tall() ? 38 : packed ? 46 : 56;  // assez haut pour un doigt
            if (other) app.gfx.middle(say("Meilleur : {0}", {app.san(chess::toSan(record_.at(record_.view() - 1), *move->best))}), PanelLeft, y + (choice ? high / 2 : 18), 20, t.accent, Align::Left, Bold, choice ? (Web ? 300 : 280) : PanelWidth);
            if (choice) {
                const SDL_Rect again{PanelRight - (Web ? 176 : 206), y, Web ? 176 : 206, high};
                const SDL_Color word = tile(app, again, isError(move->quality) ? t.accent : t.raised);
                app.gfx.middle(isError(move->quality) ? "Réessayer" : "Autre coup", again.x + 88, again.y + high / 2, 26, word, Align::Center, Title, 160);
                if (!Web) key(app, "−", again.x + again.w - 24, again.y + high / 2, 13, word, isError(move->quality) ? t.accent : t.raised);
                app.zone(again, 2);
            }
            if (other || choice) y += (choice ? high : 38) + 6;
            // Ce que faisait le meilleur coup, s'il reste de quoi lire la partie en dessous.
            const int room = std::min(48, graph(KeysTop).y - 56 - y);
            if (other && !move->better.empty() && room >= 22) y += app.gfx.paragraph(move->better, PanelLeft, y, PanelWidth, 18, ink, room) + 6;
        }
        moves_.view = {PanelLeft - 12, y, PanelWidth + 24, graph(KeysTop).y - 6 - y};
        moves_.draw(app, record_);
        drawGraph(app);
        keys(app, {{Action::L, "Reculer"}, {Action::R, "Avancer"}, {Action::X, "Flèche"}, {Action::Y, "Retourner"}, {Action::Back, "Bilan"}, {Action::Plus, "Quitter"}});
    }

    ReviewSetup setup_;
    GameRecord record_;
    std::unique_ptr<GameReview> review_;
    int teeth_ = 0;
    Steady steady_;  // ce que montre la barre d'attente
    // L'autre suite, depuis from_, où la personne joue mine_ et Stockfish l'autre camp.
    std::unique_ptr<GameRecord> line_;
    std::unique_ptr<LiveReview> live_;
    std::size_t from_ = 0;
    Color mine_ = Color::White;
    MoveList tried_;
    Uint32 playedAt_ = 0;
    bool askedHint_ = false;
    chess::Move hinted_{};  // le coup conseillé
    BoardView board_;
    MoveList moves_;
    double shown_ = 50;
    Uint32 revealAt_ = 0;
    bool ready_ = false, summary_ = true, showBest_ = true;
};

}  // namespace

std::unique_ptr<Screen> makeReviewScreen(ReviewSetup setup) { return std::make_unique<ReviewScreen>(std::move(setup)); }
