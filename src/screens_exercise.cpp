// Problèmes (base locale, Lichess et chess.com) et entraînement aux ouvertures.
#include "board_view.hpp"
#include "bots.hpp"
#include "rebuttal.hpp"
#include "puzzle_path.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>

namespace {

using chess::Color;

int themeIndex(const std::string& key) {
    for (std::size_t i = 0; i < puzzleThemes().size(); ++i) if (key == puzzleThemes()[i].key) return static_cast<int>(i);
    return 0;
}

class PuzzlesScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) return app.pop();
        const int tabs = static_cast<int>(puzzleFamilies().size());
        if (input.action == Action::L || input.action == Action::R) return open(app, (tab_ + (input.action == Action::R ? 1 : tabs - 1)) % tabs);
        if (input.action == Action::Minus) {
            app.settings.puzzleLevel = app.settings.puzzleLevel % 3 + 1;
            app.settings.save();
            return;
        }
        if (input.action == Action::X) {  // le même thème, puisé en ligne
            const bool theme = focus_.id >= 0 && focus_.id < static_cast<int>(puzzleThemes().size());
            return app.push(makePuzzleScreen(PuzzleSource::Lichess, theme ? puzzleThemes()[focus_.id].key : ""));
        }
        if (tall()) sheet_.update(input);
        const int chosen = focus_.update(app, input);
        if (chosen < 0) return;
        if (chosen >= TabId) return open(app, chosen - TabId);
        if (chosen == PathId) app.push(makePathScreen());
        else if (chosen == RushId) app.push(makeRushScreen());
        else if (chosen == MistakesId) app.push(makeMistakesScreen());
        else if (chosen == 100) app.push(makePuzzleScreen(PuzzleSource::ChessComDaily, {}));
        else if (chosen == 101) app.push(makePuzzleScreen(PuzzleSource::ChessComRandom, {}));
        else if (chosen == 102) app.push(makePuzzleScreen(PuzzleSource::LichessDaily, {}));
        else if (chosen == 103) app.push(makePuzzleScreen(PuzzleSource::Lichess, {}));
        else app.push(makePuzzleScreen(PuzzleSource::Local, puzzleThemes()[chosen].key));
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const Settings& s = app.settings;
        column(app, "chat/dou", {std::to_string(s.puzzleRating), Jaw::Pout}, levelText(s.puzzleRating), say("{0} problèmes hors ligne", {std::to_string(app.puzzles.size())}));

        // Le parcours d'abord : c'est la porte d'entrée. La jauge compte les niveaux du rang.
        const int level = currentLevel(s), rank = level / LevelsPerRank;
        if (tall()) title(app, "Problèmes", 0, 300);
        const int from = tall() ? sheet_.begin(app) : 0;
        const SDL_Rect path = tall() ? SDL_Rect{16, from, 528, 128} : SDL_Rect{424, 24, 830, 128};
        const int right = path.x + path.w - 28, long_ = tall() ? 220 : 420;
        const SDL_Color ink = choice(app, path, focus_.id == PathId);
        app.gfx.middle("Parcours", path.x + 26, path.y + 50, 62, ink, Align::Left, Title, tall() ? 240 : 340);
        app.gfx.middle(levelName(level), path.x + 26, path.y + 98, 20, ink, Align::Left, Plain, tall() ? 230 : 340);
        int finished = 0;
        for (int i = 0; i < LevelsPerRank; ++i) finished += s.levelStars(rank * LevelsPerRank + i) > 0;
        app.gfx.middle(plural(static_cast<std::size_t>(finished), "niveau terminé", "niveaux terminés"), right, path.y + 46, 20, ink, Align::Right, Bold, long_);
        gauge(app, {right - long_, path.y + 70, long_, 18}, finished / static_cast<float>(LevelsPerRank), ink, mix(focus_.id == PathId && !tall() ? t.accent : t.card, ink, 0.2F));
        app.zone(path, PathId);

        const std::size_t due = app.revisions.due(today());
        const struct { int id; const char* name; std::string detail; } extras[3] = {
            {0, "À votre niveau", tr(weakThemes(s).empty() ? "Problèmes adaptés" : "Vos points faibles d'abord")},
            {RushId, "Chrono", say("Record : {0}", {std::to_string(*std::max_element(s.rushBest.begin(), s.rushBest.end()))})},
            {MistakesId, "Mes erreurs", due == 0 ? tr("À jour") : say("{0} à revoir", {std::to_string(due)})}};
        for (int i = 0; i < 3; ++i) {
            const SDL_Rect rect = tall() ? SDL_Rect{16 + i * 178, from + 136, 172, 108} : SDL_Rect{424 + i * 280, 162, 270, 108};
            const bool focused = focus_.id == extras[i].id && !tall();
            const int pad = tall() ? 12 : 20;
            const SDL_Color word = pick(app, rect, focused, t.deep);
            app.gfx.middle(extras[i].name, rect.x + pad, rect.y + (tall() ? 32 : 42), tall() ? 32 : 42, word, Align::Left, Title, rect.w - 2 * pad);
            if (tall()) app.gfx.paragraph(extras[i].detail, rect.x + pad, rect.y + 54, rect.w - 2 * pad, 17, t.soft, 46);
            else app.gfx.middle(extras[i].detail, rect.x + 20, rect.y + 80, 19, focused ? word : t.soft, Align::Left, Plain, 232);
            app.zone(rect, extras[i].id);
        }

        std::vector<std::string> names;
        for (const auto& [name, themes] : puzzleFamilies()) names.push_back(name);
        const SDL_Rect kept = Content;
        if (tall()) Content.y = from + 256;
        tabs(app, names, tab_, {424, 288, 566, 48}, 40, TabId);
        const int grid = tall() ? Content.y : 354;  // sous les onglets, sur une ou deux lignes
        Content = kept;
        static const char* const ease[3] = {"Facile", "Moyen", "Difficile"};
        if (!tall()) minusTag(app, {1004, 288, 250, 48}, ease[s.puzzleLevel - 1], s.puzzleLevel, t.deep);
        const std::vector<const char*>& themes = puzzleFamilies()[static_cast<std::size_t>(tab_)].second;
        const int count = themes.empty() ? 4 : static_cast<int>(themes.size());
        for (int i = 0; i < count; ++i) {
            const int above = count > 4 ? 4 : 2, line = i < above ? 0 : 1, columns = line == 0 ? above : count - above, column = i - line * above;
            const int step = 840 / columns;
            const SDL_Rect rect = tall() ? SDL_Rect{16 + i % 2 * 267, grid + i / 2 * 150, i + 1 == count && i % 2 == 0 ? 528 : 261, 144} : SDL_Rect{424 + column * step, grid + line * 152, step - 10, 142};
            static const std::pair<const char*, const char*> online[4] = {
                {"Du jour", "Le problème du jour de Chess.com"}, {"Surprise", "Un problème de Chess.com au hasard"},
                {"Du jour, Lichess", "Le problème du jour de Lichess"}, {"Sans limite", "Des problèmes de Lichess à votre niveau"}};
            const int id = themes.empty() ? 100 + i : themeIndex(themes[static_cast<std::size_t>(i)]);
            const SDL_Color word = choice(app, rect, focus_.id == id, tall() ? (i / 2 + i) % 2 == 1 : (column + line) % 2 == 1);
            const int used = app.gfx.paragraph(themes.empty() ? online[i].first : puzzleThemes()[id].name, rect.x + 18, rect.y + 18, rect.w - 34, columns > 3 || tall() ? 36 : 44, word, 62, Align::Left, Title);
            app.gfx.paragraph(themes.empty() ? online[i].second : puzzleThemes()[id].description, rect.x + 18, rect.y + 30 + used, rect.w - 34, 18, word, 104 - used);
            app.zone(rect, id);
        }
        if (tall()) {
            sheet_.end(app, grid + (count + 1) / 2 * 150);
            minusTag(app, cornerTag(), ease[s.puzzleLevel - 1], s.puzzleLevel, t.deep);
            backButton(app);
            return;
        }
        footer(app, {{Action::Confirm, "Commencer"}, {Action::L, "Famille"}, {Action::Minus, "Difficulté"}, {Action::X, "Sur Lichess"}, {Action::Back, "Retour"}}, 424);
    }

private:
    static constexpr int PathId = 200, RushId = 201, MistakesId = 202, TabId = 300;

    void open(App&, int tab) {
        tab_ = tab;
        const auto& themes = puzzleFamilies()[static_cast<std::size_t>(tab)].second;
        focus_.id = themes.empty() ? 100 : themeIndex(themes.front());
    }

    int tab_ = 0;
    Sheet sheet_;
    Focus focus_{PathId};
};

// Une suite de coups à retrouver : problème tactique ou variante d'ouverture.
class ExerciseScreen : public Screen {
public:
    ExerciseScreen(PuzzleSource source, std::string theme) : source_(source), theme_(std::move(theme)) {}

    explicit ExerciseScreen(int level) : level_(level) {}

    // session : la séance du jour mêle des ratés à revoir et des nouveaux, qui comptent.
    explicit ExerciseScreen(std::vector<Puzzle> queue, bool session = false) : queue_(std::move(queue)), session_(session) {}

    ExerciseScreen(const Lesson& lesson, bool revision) : lesson_(&lesson), revision_(revision) {
        Puzzle puzzle;
        puzzle.start = chess::initialPosition();
        puzzle.moves = chess::parsePgn(lesson.line).moves;
        puzzle.title = lesson.name;
        puzzle.opponentFirst = lesson.side == Color::Black;
        begin(puzzle);
    }

    const GameRecord* record() const override { return &record_; }

    void update(App& app, const Input& input) override {
        if (!requested_ && lesson_ == nullptr) next(app);
        if (loading_) {
            if (auto puzzle = fromLichess() ? app.library.takePuzzle() : app.chesscom.takePuzzle()) begin(*puzzle);
            else if (!(fromLichess() ? app.library.loading() : app.chesscom.loading())) failed_ = true;
        }
        if (input.action == Action::Back) {
            if (!input.direct && board_.cancel()) return;
            if (loading_ && fromLichess()) app.library.cancel();
            else if (loading_) app.chesscom.cancelPuzzle();
            if (level_ >= 0 && !results_.empty()) {
                return app.leave("Quitter le niveau ?", "Il faudra recommencer ses cinq problèmes.");
            }
            return loading_ ? app.pop() : app.leave("Quitter l'exercice ?");
        }
        if (loading_) {
            if (failed_ && input.action == Action::Confirm) next(app);
            return;
        }
        if (rebuttal_.active() && !rebuttal_.update(app, board_, record_, input)) return;
        if (browse(record_, input.action)) return board_.show(app, record_);
        if (const auto ply = moves_.update(app, input, record_)) record_.goTo(*ply);
        const bool myTurn = !done() && record_.atEnd() && (record_.size() % 2 == 1) == puzzle_.opponentFirst;
        if (done()) {
            if (input.action == Action::Confirm) {
                if (lesson_ != nullptr && onDone) return app.completed();
                return levelDone() ? finishLevel(app) : revision_ ? nextRevision(app) : next(app);
            }
            if (lesson_ != nullptr && (input.action == Action::Y || (input.tapped && app.hit(input.x, input.y) == BotZone))) return playOn(app);
            if (input.action == Action::X && lesson_ != nullptr) {
                return app.replace(makeExplorerScreen(lesson_, puzzle_.moves.size()));
            }
            if (input.action == Action::X) begin(puzzle_, true);
        } else if (myTurn) {
            if (board_.wrong >= 0 && app.now() - wrongAt_ > 700) board_.wrong = -1;
            if (input.action == Action::X) return help(app);
            if (input.action == Action::Y) return reveal(app);
            if (const auto move = board_.update(app, input, true)) answer(app, *move);
        } else if (record_.atEnd() && app.now() - turnAt_ > (record_.size() == 0 ? 700U : 420U)) {
            advance(app);
        }
        board_.show(app, record_);
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        if (lesson_ != nullptr) share(330);
        board_.draw(app, !loading_);
        std::string title = puzzle_.title, detail;
        if (loading_) title = failed_ ? "Problème indisponible" : "Chargement...";
        else if (lesson_ != nullptr) detail = tr(revision_ ? "Révision, sans aide" : "Entraînement de mémoire");
        else if (level_ >= 0) {
            title = levelName(level_);
            detail = say("Problème {0} sur {1}, difficulté {2}",
                         {std::to_string(std::min<std::size_t>(PuzzlesPerLevel, results_.size() + (scored_ ? 0 : 1))),
                          std::to_string(PuzzlesPerLevel), std::to_string(puzzle_.rating)});
        } else if (fromLichess()) {
            for (const PuzzleTheme& theme : puzzleThemes()) if (!theme_.empty() && theme_ == theme.key) title = theme.name;
            detail = say("Problème Lichess, difficulté {0}", {std::to_string(puzzle_.rating)});
        } else if (source_ != PuzzleSource::Local) detail = "Problème chess.com, non classé";
        else {
            for (const PuzzleTheme& theme : puzzleThemes()) {
                if (theme_ == theme.key) title = theme.name;
            }
            if (!queue_.empty()) title = say(session_ ? "Problème {0} sur {1}" : "À revoir, {0} sur {1}", {std::to_string(queued_), std::to_string(queue_.size())});
            detail = say("Difficulté {0}", {std::to_string(puzzle_.rating)});
        }
        // Le thème exact n'est révélé qu'à la fin : ce serait un indice.
        const bool open = (source_ == PuzzleSource::Local && lesson_ == nullptr) || (fromLichess() && theme_.empty());
        if (!loading_ && done() && level_ < 0 && open) detail = withThemes(app, detail, 300);

        std::string line1, line2;
        if (loading_) {
            line1 = failed_ ? (fromLichess() ? app.library.error() : app.chesscom.error())
                            : say("Récupération du problème sur {0}", {fromLichess() ? "Lichess" : "chess.com"});
            line2 = failed_ ? "A pour réessayer" : "Un instant";
        } else if (done()) {
            line1 = revealed_ ? "Voici la solution" : lesson_ != nullptr ? "Variante maîtrisée !"
                : mistakes_ > 0 || helped_ ? "Résolu, avec un coup de pouce" : "Bravo, problème résolu !";
            line2 = revealed_ && !record_.atEnd() ? "R pour dérouler les coups"
                : lesson_ != nullptr && onDone ? nextReview(app)
                : revision_ ? nextReview(app) + ". " + tr("A pour la suivante")
                : lesson_ != nullptr ? "A pour recommencer, X pour explorer la suite"
                : levelDone() ? "A pour voir votre résultat"
                : comesBack_ && ratingDelta_ != 0 ? say("Niveau {0}. Il reviendra demain.", {std::to_string(ratingDelta_)})
                : comesBack_ ? "Ce problème reviendra demain"
                : ratingDelta_ == 0 ? "A pour continuer"
                : say("Niveau {0}. A pour continuer", {(ratingDelta_ > 0 ? "+" : "") + std::to_string(ratingDelta_)});
        } else if (rebuttal_.active()) {
            line1 = rebuttal_.headline(app);
            line2 = rebuttal_.text();
        } else if (wrong()) {
            line1 = lesson_ != nullptr ? "Ce n'est pas le coup de la variante" : "Ce n'est pas le bon coup";
            line2 = "Réessayez, ou X pour un indice";
        } else {
            line1 = record_.size() <= (puzzle_.opponentFirst ? 1U : 0U)
                ? lesson_ != nullptr ? "Jouez la variante de mémoire" : "Trouvez le meilleur coup"
                : "Bien vu, continuez";
            line2 = say("Coup {0} sur {1}", {std::to_string(record_.size() / 2 + 1), std::to_string((puzzle_.moves.size() + 1) / 2)});
            if (board_.hint >= 0) line2 = "Jouez la pièce en vert, ou Y pour voir le coup";
        }

        drawStage(app);
        below(app, Block);
        const SDL_Color ink = panel(app, Block);
        const bool ended = lesson_ != nullptr && done() && !onDone, packed = tight(Block) && ended;
        const bool white = mySide() == Color::White;
        if (!packed) app.gfx.middle(title, PanelLeft, Block + (tall() ? 28 : 38), tall() ? 38 : 46, ink, Align::Left, Title, level_ >= 0 ? 320 : PanelWidth);
        const int second = Block + (tall() ? 60 : 76);
        if (!packed) app.gfx.middle(detail, PanelLeft, second, 17, t.soft, Align::Left, Plain, 300);
        if (!loading_ && !packed) {
            const int width = app.gfx.middle(white ? "Vous avez les Blancs" : "Vous avez les Noirs", PanelRight, second, 17, ink, Align::Right, Plain, 172);
            app.gfx.circle(PanelRight - width - 16, second, 9, ink::Cream);
            if (!white) app.gfx.circle(PanelRight - width - 16, second, 7, ink::Night);
        }
        for (int i = 0; i < PuzzlesPerLevel && level_ >= 0; ++i) {
            const SDL_Rect mouth{PanelRight - (PuzzlesPerLevel - i) * 35, Block + (tall() ? 14 : 24), 32, 28};
            if (i < static_cast<int>(results_.size())) result(app, mouth, results_[i] ? 1 : -1);
            else app.gfx.fill({mouth.x + 4, mouth.y + 11, 24, 6}, t.raised);
        }

        // Une explication tient sur deux ou trois lignes : l'encadré grandit avec elle.
        const SDL_Rect strip{PanelLeft, Block + (packed ? 8 : tall() ? 80 : 98), PanelWidth, std::max(78, (rebuttal_.active() ? app.gfx.paragraphHeight(line2, PanelWidth - 36, 18) : 0) + 56)};
        const SDL_Color ground = loading_ || (done() && revealed_) ? t.raised : done() ? Good : wrong() ? ink::Red : t.raised, word = tile(app, strip, ground);
        app.gfx.middle(line1, strip.x + 18, strip.y + 27, 32, word, Align::Left, Title, strip.w - 36);
        if (rebuttal_.active()) app.gfx.paragraph(line2, strip.x + 18, strip.y + 46, strip.w - 36, 18, word);
        else app.gfx.middle(line2, strip.x + 18, strip.y + 58, 18, word, Align::Left, Plain, strip.w - 36);
        int y = strip.y + strip.h + 12;
        const int room = tall() ? KeysTop - (ended ? 84 : 8) - y : ended ? 72 : 96;
        if (lesson_ != nullptr && (!revision_ || done()) && room > 20) y += app.gfx.paragraph(lessonText(), PanelLeft, y, PanelWidth, 18, ink, room) + 4;
        if (ended) drawPlayOn(app);
        else {
            moves_.view = {PanelLeft - 12, y, PanelWidth + 24, KeysTop - 6 - y};
            moves_.draw(app, record_);
        }

        std::vector<Hint> commands;
        if (loading_) {
            if (failed_) commands = {{Action::Confirm, "Réessayer"}};
        } else if (done()) {
            commands = {{Action::Confirm, lesson_ != nullptr && onDone ? "Terminer" : lesson_ != nullptr && !revision_ ? "Recommencer" : "Suivant"},
                        {Action::X, lesson_ != nullptr ? "Explorer" : "Rejouer"}};
        } else if (rebuttal_.active()) {
            commands = {{Action::Confirm, "Réessayer"}, {Action::X, "Indice"}, {Action::Y, "Solution"}};
        } else {
            commands = {{Action::X, "Indice"}, {Action::Y, "Solution"}};
        }
        if (!loading_ && !rebuttal_.active()) commands.insert(commands.end(), {{Action::L, "Reculer"}, {Action::R, "Avancer"}});
        commands.push_back({Action::Back, loading_ ? "Retour" : "Quitter"});
        keys(app, commands, commands.front().first == Action::Confirm);
    }

private:
    static constexpr int Block = 288, BotZone = 700;

    // --- La leçon est sue : la suite se joue contre un bot, depuis la même position.
    void drawPlayOn(App& app) {
        const Theme& t = app.theme();
        const BotProfile& bot = botByKey(app.settings.bot);
        const SDL_Rect rect{PanelLeft, KeysTop - (tall() ? 76 : 80), PanelWidth, 70};
        const SDL_Color word = tile(app, rect, t.accent);
        avatar(app, bot.key, {rect.x, rect.y, 78, rect.h}, app.theme().stage);
        app.gfx.middle("Jouer la suite", rect.x + 96, rect.y + 27, 36, word, Align::Left, Title, 330);
        app.gfx.middle(say("Contre {0}", {bot.name}) + ", " + std::to_string(bot.elo), rect.x + 96, rect.y + 53, 17, word, Align::Left, Plain, 330);
        key(app, "Y", rect.x + rect.w - 40, rect.y + rect.h / 2, 19, t.deep, t.onDeep);
        app.zone(rect, BotZone);
    }

    void playOn(App& app) {
        GameSetup setup;
        setup.opponent = app.settings.bot;
        setup.human = lesson_->side;
        // Une avance prise en récitant ne dit rien du niveau : la partie ne compte pas dans les statistiques.
        resumeOr(app, setup, [&app, setup, record = record_] { resumeGame(app, {setup, record, {0, 0}, true, 0}); });
    }

    bool wrong() const { return board_.wrong >= 0 || feedbackWrong_; }

    void drawStage(App& app) {
        const SDL_Rect scene = sceneOf(Block);
        const bool learning = lesson_ != nullptr;
        const auto show = [&](SDL_Color ground, const char* cat, const char* word, Jaw jaw) { stage(app, scene, ground, cat, upper(tr(word)), jaw); };
        if (loading_) failed_ ? show(ink::Red, "court/las", "Raté", Jaw::Pout) : show(app.theme().stage, "court/bas", "Hum...", Jaw::Flat);
        else if (done()) revealed_ ? show(app.theme().dark, "court/lun", "Voilà", Jaw::Flat) : show(app.theme().accent, learning ? "court/jol-rouge" : "court/joi", "Bravo !", Jaw::Grin);
        else if (wrong()) show(ink::Red, "court/eff", "Non !", Jaw::Pout);
        else if (board_.hint >= 0) show(app.theme().stage, learning ? "court/lun-rouge" : "court/dou", "Indice", Jaw::Flat);
        else if (record_.size() <= (puzzle_.opponentFirst ? 1U : 0U)) show(app.theme().stage, learning ? "court/lun-rouge" : "court/dou", "Cherchez", Jaw::Grin);
        else show(app.theme().stage, learning ? "court/lun-rouge" : "court/vus", "Bien vu !", Jaw::Grin);
    }

    // --- Révision des ouvertures
    std::string nextReview(const App& app) const {
        const auto card = app.revisions.openings().find(lesson_->name);
        const int days = card == app.revisions.openings().end() ? 1 : std::max(1, card->second.due - today());
        return say("À revoir dans {0}", {plural(static_cast<std::size_t>(days), "jour", "jours")});
    }

    void nextRevision(App& app) {
        if (const Lesson* lesson = lessonToRevise(app)) return app.replace(makeLessonScreen(*lesson, true));
        app.announce({tr("Révision terminée, à demain !")});
        app.pop();
    }

    bool fromLichess() const { return source_ == PuzzleSource::Lichess || source_ == PuzzleSource::LichessDaily; }

    // Avant le premier coup l'idée, ensuite le sens du dernier coup ; un indice explique le coup cherché.
    std::string lessonText() const {
        const std::size_t ply = record_.view();
        if (done() && record_.atEnd()) return say("Et ensuite ? {0}", {lesson_->plan});
        if (board_.hint >= 0 && record_.atEnd()) return say("Le but du coup : {0}", {lesson_->notes[ply]});
        return ply == 0 ? lesson_->idea : lesson_->notes[ply - 1];
    }

    bool done() const { return record_.size() == puzzle_.moves.size(); }

    Color mySide() const {
        const Color first = puzzle_.start.sideToMove;
        return !puzzle_.opponentFirst ? first : first == Color::White ? Color::Black : Color::White;
    }

    // Ajoute les thèmes du problème, tant qu'ils tiennent sur la ligne.
    std::string withThemes(App& app, std::string line, int width) const {
        for (const PuzzleTheme& theme : puzzleThemes()) {
            if (theme.key[0] == 0 || !puzzle_.hasTheme(theme.key)) continue;
            const std::string longer = line + ", " + tr(theme.name);
            if (app.gfx.textWidth(longer, 17) <= width) line = longer;
        }
        return line;
    }

    void next(App& app) {
        requested_ = true;
        failed_ = false;
        if (lesson_ != nullptr) return begin(puzzle_);
        if (!queue_.empty()) {
            if (queued_ >= queue_.size()) {
                app.announce({say("Révision terminée : {0} sur {1} du premier coup", {std::to_string(found_), std::to_string(queue_.size())})});
                return onDone ? app.completed() : app.pop();
            }
            return begin(queue_[queued_++]);
        }
        if (source_ != PuzzleSource::Local) {
            // Le problème du jour ne change pas : après lui, on enchaîne au hasard.
            const bool daily = (source_ == PuzzleSource::ChessComDaily || source_ == PuzzleSource::LichessDaily) && puzzle_.moves.empty();
            loading_ = true;
            if (fromLichess()) return app.library.requestPuzzle(daily, theme_, app.settings.puzzleRating + (theme_.empty() ? 0 : (app.settings.puzzleLevel - 2) * 250));
            app.chesscom.requestPuzzle(daily);
            return;
        }
        Puzzle puzzle;
        // Dans un niveau aussi, chaque problème est un peu plus dur que le précédent.
        const int target = level_ >= 0 ? levelRating(level_) + static_cast<int>(results_.size()) * 15 - 30 : app.settings.puzzleRating + (theme_.empty() ? 0 : (app.settings.puzzleLevel - 2) * 250);
        // Sans thème choisi, un problème sur deux travaille un point faible.
        std::string theme = theme_;
        const std::vector<std::string> weak = level_ < 0 && theme.empty() ? weakThemes(app.settings) : std::vector<std::string>{};
        if (!weak.empty() && app.random() % 2 == 0) theme = weak[app.random() % std::min<std::size_t>(3, weak.size())];
        if (!app.puzzles.pick(theme, target, app.settings.solvedIds, app.random, puzzle)) {
            app.toast("Aucun problème disponible pour ce thème");
            return app.pop();
        }
        begin(puzzle);
    }

    bool levelDone() const { return level_ >= 0 && results_.size() == PuzzlesPerLevel; }

    void finishLevel(App& app) {
        const int firstTry = static_cast<int>(std::count(results_.begin(), results_.end(), true)), stars = starsFor(firstTry);
        const int level = level_;
        app.settings.setLevelStars(level, stars);
        app.settings.save();
        const std::string score = say("{0} du premier coup sur 5.", {plural(firstTry, "problème trouvé", "problèmes trouvés")}) + " ";
        // Une note par étoile, de plus en plus haute.
        static constexpr float notes[3] = {1, 1.26F, 1.498F};
        for (int i = 0; i < stars; ++i) app.audio.play("etoile", 1, notes[i], 150 + i * 260);
        app.audio.play(stars == 0 ? "nulle" : "niveau", 1, 1, 200 + stars * 260);
        if (stars == 0) {
            return app.ask("Niveau à refaire", score + tr("Il en faut 3 pour passer au suivant."), {"Réessayer", "Retour au parcours"}, [&app, level](int choice) {
                if (choice == 0) app.replace(makeLevelScreen(level));
                else app.pop();
            });
        }
        const bool last = level + 1 == LevelCount;
        const bool promoted = !last && (level + 1) % LevelsPerRank == 0;
        app.ask(promoted ? say("Nouveau rang : {0} !", {ranks()[(level + 1) / LevelsPerRank].name}) : "Niveau réussi !",
                score + say("Vous gagnez {0}.", {plural(stars, "étoile", "étoiles")}), {last ? "Rejouer" : "Niveau suivant", "Retour au parcours"},
                [&app, level, last](int choice) {
                    if (choice == 0) app.replace(makeLevelScreen(last ? level : level + 1));
                    else app.pop();
                });
    }

    void begin(const Puzzle& source, bool replay = false) {
        const Puzzle puzzle = source;  // source peut être puzzle_ lui-même
        puzzle_ = puzzle;
        record_ = GameRecord(puzzle.start);
        board_.reset();
        board_.flipped = mySide() == Color::Black;
        board_.cursor = board_.flipped ? 52 : 12;
        board_.hint = board_.wrong = -1;
        moves_ = MoveList{};
        loading_ = failed_ = revealed_ = helped_ = feedbackWrong_ = comesBack_ = false;
        rebuttal_.close();
        scored_ = replay;
        mistakes_ = ratingDelta_ = 0;
        turnAt_ = SDL_GetTicks();
    }

    void advance(App& app) {
        record_.play(puzzle_.moves[record_.size()]);
        turnAt_ = app.now();
        feedbackWrong_ = false;
        board_.wrong = -1;
    }

    void answer(App& app, const chess::Move& move) {
        const chess::Move& expected = puzzle_.moves[record_.size()];
        if (!(move == expected)) {
            // Un autre mat vaut la solution.
            chess::Position after = record_.last();
            chess::Undo undo;
            chess::makeMove(after, move, undo);
            const bool mates = lesson_ == nullptr && chess::isInCheck(after, after.sideToMove) &&
                               chess::legalMoves(after).empty();
            if (!mates) {
                ++mistakes_;
                feedbackWrong_ = true;
                wrongAt_ = app.now();
                board_.cancel();
                app.audio.play("faux"), app.feel(App::Mood::Sorry);
                score(app, false);
                return lesson_ == nullptr ? rebuttal_.open(app, board_, record_.last(), move) : board_.reject(app, move);
            }
            puzzle_.moves.resize(record_.size());
            puzzle_.moves.push_back(move);
        }
        advance(app);
        if (!done()) return;
        score(app, true);
        app.audio.play("juste", 1, 1, 260), app.feel(App::Mood::Happy, 260);
    }

    void help(App& app) {
        // La pièce, et rien de plus : le coup se demande avec « Solution », jamais d'un appui de trop.
        const int from = puzzle_.moves[record_.size()].from;
        if (board_.hint == from) return;
        board_.cancel();
        helped_ = true;
        score(app, false);
        board_.hint = from;
        app.audio.play("indice");
    }

    void reveal(App& app) {
        board_.cancel();
        score(app, false);
        revealed_ = true;
        const std::size_t from = record_.size();
        while (!done()) advance(app);
        record_.goTo(from);
    }

    // Seule la première issue compte pour le classement.
    void score(App& app, bool solved) {
        if (scored_) return;
        if (lesson_ != nullptr) {  // de mémoire : la première issue décide de la prochaine révision
            scored_ = true;
            return app.revisions.opening(lesson_->name, solved, today());
        }
        scored_ = true;
        const bool known = app.revisions.knows(puzzle_.id);
        if (source_ == PuzzleSource::Local) {
            app.revisions.puzzle(puzzle_.id, solved, today(), todayText());
            comesBack_ = !solved;
        }
        found_ += solved;
        if (queue_.empty() ? source_ != PuzzleSource::Local && !fromLichess() : !session_ || known) return;
        for (const PuzzleTheme& theme : puzzleThemes()) {
            if (theme.key[0] != 0 && std::string(theme.key) != "endgame" && puzzle_.hasTheme(theme.key)) app.settings.noteTheme(theme.key, solved);
        }
        if (level_ >= 0) results_.push_back(solved);
        Settings& s = app.settings;
        const int before = s.puzzleRating;
        s.puzzleRating = std::clamp(before + ratingChange(before, puzzle_.rating, solved), 400, 3000);
        ratingDelta_ = s.puzzleRating - before;
        if (solved) {
            ++s.puzzlesSolved;
            s.bestStreak = std::max(s.bestStreak, ++s.puzzleStreak);
            s.markSolved(puzzle_.id);
        } else {
            ++s.puzzlesFailed;
            s.puzzleStreak = 0;
        }
        s.save();
    }

    PuzzleSource source_ = PuzzleSource::Local;
    std::string theme_;
    const Lesson* lesson_ = nullptr;
    bool revision_ = false;
    std::vector<Puzzle> queue_;  // problèmes imposés, à la suite
    bool session_ = false;
    std::size_t queued_ = 0;
    int found_ = 0;              // réussis du premier coup
    Rebuttal rebuttal_;
    bool comesBack_ = false;     // raté : il reviendra
    int level_ = -1;             // niveau du parcours, ou -1
    std::vector<bool> results_;  // vrai : trouvé du premier coup
    Puzzle puzzle_;
    GameRecord record_;
    BoardView board_;
    MoveList moves_;
    bool requested_ = false, loading_ = false, failed_ = false;
    bool revealed_ = false, helped_ = false, scored_ = false, feedbackWrong_ = false;
    int mistakes_ = 0, ratingDelta_ = 0;
    Uint32 turnAt_ = 0, wrongAt_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makePuzzlesScreen() { return std::make_unique<PuzzlesScreen>(); }
std::unique_ptr<Screen> makePuzzleScreen(PuzzleSource source, const std::string& theme) {
    return std::make_unique<ExerciseScreen>(source, theme);
}
std::unique_ptr<Screen> makePuzzlesScreen(std::vector<Puzzle> queue) { return std::make_unique<ExerciseScreen>(std::move(queue)); }
std::unique_ptr<Screen> makeSessionPuzzlesScreen(std::vector<Puzzle> queue) { return std::make_unique<ExerciseScreen>(std::move(queue), true); }
std::unique_ptr<Screen> makeLessonScreen(const Lesson& lesson, bool revision) { return std::make_unique<ExerciseScreen>(lesson, revision); }
const Lesson* lessonToRevise(const App& app) {
    for (const std::string& name : app.revisions.dueOpenings(today())) if (const Lesson* lesson = lessonNamed(name)) return lesson;
    return nullptr;
}
std::unique_ptr<Screen> makeLevelScreen(int level) { return std::make_unique<ExerciseScreen>(level); }
