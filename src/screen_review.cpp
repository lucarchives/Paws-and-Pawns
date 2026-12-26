// Bilan d'une partie : précision, jugement de chaque coup, explications et reprise des erreurs.
#include "board_view.hpp"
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
    }

    void update(App& app, const Input& input) override {
        if (!review_) review_ = std::make_unique<GameReview>(record_, app.openings);
        if (!ready_) {
            if (input.action == Action::Back) return app.pop();
            ready_ = review_->ready();
            // Une dent de plus à chaque dixième.
            const int tooth = static_cast<int>(review_->progress() * 10);
            if (tooth > teeth_ && !ready_) app.audio.play("dent", 1, 1 + tooth * 0.05F);
            teeth_ = tooth;
            if (ready_) finished(app);
            return;
        }
        if (summary_) {
            if (input.action == Action::Back) return app.pop();
            if (graphTouched(input)) summary_ = false;
            else if (input.action == Action::Confirm || (input.tapped && app.hit(input.x, input.y) == 1)) {
                summary_ = false;
                record_.goTo(0);
            }
            board_.reset();
            return;
        }
        if (attempt_) return updateAttempt(app, input);
        if (input.action == Action::Back) {
            summary_ = true;
            return;
        }
        if (input.action == Action::Y) board_.flipped = !board_.flipped;
        if (input.action == Action::X) showBest_ = !showBest_;
        if (input.action == Action::Minus || (input.tapped && app.hit(input.x, input.y) == 2)) return startAttempt(app);
        Action action = input.action;
        if (action == Action::Left) action = Action::L;
        if (action == Action::Right || action == Action::Confirm) action = Action::R;
        if (action == Action::Up) jump(app, -1);
        if (action == Action::Down) jump(app, 1);
        browse(record_, action);
        graphTouched(input);
        if (const auto ply = moves_.update(app, input, record_)) record_.goTo(*ply);
        // Toucher la moitié droite du plateau avance, la gauche recule.
        const SDL_Point point{input.x, input.y};
        if (input.tapped && SDL_PointInRect(&point, &board_.rect)) {
            browse(record_, input.x > board_.rect.x + board_.rect.w / 2 ? Action::R : Action::L);
        }
        refresh(app);
    }

    void draw(App& app) override {
        if (!ready_) return waiting(app, "Analyse des coups...", review_ ? review_->progress() : 0);
        if (summary_) return drawSummary(app);
        drawMoves(app);
    }

private:
    // Analyse terminée : la précision va dans l'historique, les erreurs dans les révisions.
    void finished(App& app) {
        app.audio.play("juste");
        if (setup_.game > 0) app.history.reviewed(setup_.game, review_->side(Color::White).accuracy, review_->side(Color::Black).accuracy);
        if (!setup_.mine) return;
        const int added = app.revisions.collect(record_, review_->verdict(), *setup_.mine, setup_.opponent, setup_.date);
        if (added > 0) app.toast(say("{0} dans « Mes erreurs »", {plural(added, "position à revoir", "positions à revoir")}));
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
        if (showBest_ && move != nullptr && move->best && !(*move->best == record_.moves()[record_.view() - 1])) board_.arrow = move->best;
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

    // --- Rejouer une erreur
    void startAttempt(App& app) {
        const ReviewedMove* move = current();
        if (move == nullptr || !isError(move->quality) || !move->best) return app.toast("Choisissez d'abord une erreur");
        attempt_ = std::make_unique<GameRecord>(record_.at(record_.view() - 1));
        solved_ = false;
        board_.badge.clear();
        board_.arrow.reset();
        board_.reset();
        board_.cursor = move->best->from ^ 8;
        message_ = say("Trouvez mieux que {0}", {app.san(record_.sans()[record_.view() - 1])});
    }

    void updateAttempt(App& app, const Input& input) {
        const chess::Move best = *current()->best;
        if (input.action == Action::Back || input.action == Action::Minus || (solved_ && input.action == Action::Confirm)) {
            attempt_.reset();
            board_.reset();
            board_.wrong = board_.hint = -1;
            return refresh(app);
        }
        if (input.action == Action::X && !solved_) {
            board_.hint = best.from;
            app.audio.play("indice");
            message_ = "Jouez la pièce en vert";
        }
        if (const auto move = board_.update(app, input, !solved_)) {
            if (*move == best) {
                attempt_->play(best);
                solved_ = true;
                board_.wrong = -1;
                board_.badge = "meilleur";
                message_ = "Oui, c'était le meilleur coup !";
                app.audio.play("juste", 1, 1, 260);
            } else {
                app.audio.play("faux");
                board_.reject(move->to);
                message_ = "Ce n'est pas le meilleur coup, essayez encore";
            }
        }
        board_.show(app, *attempt_);
    }

    // --- Dessin
    const SDL_Rect graph() const { return summary_ ? SDL_Rect{0, 498, ScreenWidth, 108} : SDL_Rect{SidePanel.x, 540, SidePanel.w, KeysTop - 540}; }

    bool graphTouched(const Input& input) {
        const SDL_Rect area = graph();
        const SDL_Point point{input.x, input.y};
        if (!(input.tapped || (input.held && !summary_)) || !SDL_PointInRect(&point, &area) || record_.size() == 0) return false;
        const double part = static_cast<double>(input.x - area.x) / area.w;
        record_.goTo(static_cast<std::size_t>(std::lround(part * static_cast<double>(record_.size()))));
        return true;
    }

    void drawGraph(App& app) {
        const Theme& t = app.theme();
        const SDL_Rect area = graph();
        app.gfx.fill(area, summary_ ? ink::Night : t.raisedToo);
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
        if (!summary_) app.gfx.fill({static_cast<int>(xOf(static_cast<int>(record_.view()))) - 3, area.y, 6, area.h}, ink::Amber);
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
        talkingCat(app, white ? (accuracy >= 75 ? "blanc/fier" : "blanc/vus") : accuracy >= 75 ? "noir/vus" : "noir/base", x + 18 * scale, -6 * scale, scale, t.back, {decimal(accuracy), jaw});
        app.gfx.clip(nullptr);
        const SDL_Color ink = tile(app, name, white ? ink::Cream : ink::Night);
        const std::string rating = player.detail.empty() ? std::string{} : ", " + tr(player.detail);
        app.gfx.middle(shortName(tr(player.name)) + rating, x + 170, name.y + 28, 44, ink, Align::Center, Title, 310);
    }

    void drawSummary(App& app) {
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
            medal(app, info.key, {table.x + 168, y - 15, 31, 31});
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
                app.gfx.middle(value < 0 ? "−" : std::to_string(static_cast<int>(std::lround(value))), x, rect.y + 26, 34, word, Align::Center, Title, 42);
            }
        }
        const SDL_Rect go{768, 614, 486, 52};
        const SDL_Color word = tile(app, go, t.accent);
        app.gfx.middle("Revoir les coups", go.x + 20, go.y + 26, 40, word, Align::Left, Title, 390);
        key(app, "A", go.x + go.w - 36, go.y + 26, 17, t.deep, t.onDeep);
        app.zone(go, 1);
        footer(app, {{Action::Confirm, "Revoir les coups"}, {Action::Back, "Retour"}});
    }

    void drawMoves(App& app) {
        const Theme& t = app.theme();
        board_.draw(app, attempt_ != nullptr && !solved_);
        const ReviewedMove* move = current();
        const SDL_Rect scene{SidePanel.x, 0, SidePanel.w, 276};
        const int score = attempt_ ? review_->scoreAt(record_.view() - 1) : review_->scoreAt(record_.view());
        if (attempt_) {
            const bool refused = !solved_ && board_.wrong >= 0;
            stage(app, scene, solved_ ? t.accent : refused ? ink::Red : ink::Pink, solved_ ? "court/joi" : refused ? "court/eff" : "court/dou",
                  upper(tr(solved_ ? "Bravo !" : refused ? "Non !" : "À vous")), refused ? Jaw::Pout : Jaw::Grin);
        } else if (move == nullptr) {
            stage(app, scene, ink::Pink, "court/vus", upper(tr("Départ")));
        } else {
            verdict(app, scene, move->quality);
            const QualityInfo& info = qualityInfo(move->quality);
            app.gfx.middle(scoreText(move->after), scene.x + 20, 44, 52, inkOn(app, {info.r, info.g, info.b, 255}), Align::Left, Title, 140);
        }
        const SDL_Color ink = panel(app, 290);
        evalBar(app, 276, shown_, winChance(score));
        int y = 304;
        if (attempt_) {
            app.gfx.middle(solved_ ? "Bien joué" : "À vous de jouer", PanelLeft, 324, 36, t.accent, Align::Left, Title, PanelWidth);
            y = 352 + app.gfx.paragraph(message_, PanelLeft, 348, PanelWidth, 20, ink, 52);
        } else if (move == nullptr) {
            app.gfx.middle("Position de départ", PanelLeft, 324, 36, t.accent, Align::Left, Title, PanelWidth);
            y = 352 + app.gfx.paragraph("Avancez coup par coup, ou sautez d'un moment clé à l'autre avec haut et bas.", PanelLeft, 348, PanelWidth, 20, ink, 52);
        } else {
            y += app.gfx.paragraph(move->comment, PanelLeft, y, PanelWidth, 20, ink, 78) + 6;
            const bool other = move->best && !(*move->best == record_.moves()[record_.view() - 1]) && move->quality != Quality::Theory;
            const bool retry = isError(move->quality) && move->best;
            if (other) app.gfx.middle(say("Meilleur : {0}", {app.san(chess::toSan(record_.at(record_.view() - 1), *move->best))}), PanelLeft, y + 18, 20, t.accent, Align::Left, Bold, retry ? 300 : PanelWidth);
            if (retry) {
                const SDL_Rect again{PanelRight - 176, y, 176, 38};
                const SDL_Color word = tile(app, again, t.accent);
                app.gfx.middle("Réessayer", again.x + 88, again.y + 19, 26, word, Align::Center, Title, 160);
                app.zone(again, 2);
            }
            if (other || retry) y += 44;
        }
        moves_.view = {PanelLeft - 12, y, PanelWidth + 24, 534 - y};
        moves_.draw(app, record_);
        drawGraph(app);
        if (attempt_) return keys(app, solved_ ? std::vector<Hint>{{Action::Confirm, "Continuer"}} : std::vector<Hint>{{Action::X, "Indice"}, {Action::Back, "Renoncer"}}, solved_);
        std::vector<Hint> commands{{Action::L, "Reculer"}, {Action::R, "Avancer"}, {Action::X, "Flèche"}, {Action::Y, "Retourner"}, {Action::Back, "Bilan"}};
        if (move != nullptr && isError(move->quality)) commands.insert(commands.begin() + 3, {Action::Minus, "Réessayer"});
        keys(app, commands);
    }

    ReviewSetup setup_;
    GameRecord record_;
    std::unique_ptr<GameReview> review_;
    std::unique_ptr<GameRecord> attempt_;
    std::string message_;
    int teeth_ = 0;
    BoardView board_;
    MoveList moves_;
    double shown_ = 50;
    bool ready_ = false, summary_ = true, showBest_ = true, solved_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeReviewScreen(ReviewSetup setup) { return std::make_unique<ReviewScreen>(std::move(setup)); }
