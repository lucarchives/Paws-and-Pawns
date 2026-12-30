// Exercices de Lichess : un objectif à atteindre contre Stockfish.
#include "board_view.hpp"
#include "live_review.hpp"
#include "practice.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>

namespace {

using chess::Color;

std::string doneKey(const std::string& study, const std::string& chapter) { return "li-" + study + "-" + chapter; }

class StudiesScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (sort_.update(app, input)) {
            const std::vector<int> shown = list(app);
            if (std::find(shown.begin(), shown.end(), focus_.id) == shown.end()) focus_.id = shown.empty() ? TabId + tab_ : shown.front();
            return;
        }
        if (input.action == Action::Back) return app.pop();
        if (input.action == Action::L || input.action == Action::R) return open(app, (tab_ + (input.action == Action::R ? 1 : Tabs - 1)) % Tabs);
        if (tall()) sheet_.update(input);
        const int chosen = focus_.update(app, input);
        if (chosen >= TabId) return open(app, chosen - TabId);
        if (chosen >= 0) app.push(makePracticeScreen(practiceStudies()[chosen]));
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const auto& studies = practiceStudies();
        if (tall()) title(app, "Exercices", 0, 300);
        column(app, "chat/vus", {"LICHESS"}, plural(studies.size(), "exercice", "exercices"), "En ligne, sans compte. Atteignez l'objectif contre Stockfish.");
        tabs(app, {Groups, Groups + Tabs}, tab_, {410, 24, 548, 50}, 42, TabId);
        SortPanel::tag(app, tall() ? cornerTag() : SDL_Rect{974, 24, 280, 50}, t.deep);
        const int from = tall() ? sheet_.begin(app) : 0;
        const std::vector<int> shown = list(app);
        if (shown.empty()) app.gfx.paragraph("Aucun exercice de cette difficulté ici. Appuyez sur − pour en afficher d'autres.", Content.x, tall() ? from + 10 : 120, Content.w, 22, t.onBack);
        const int rows = (static_cast<int>(shown.size()) + 1) / 2, height = tall() ? 92 : rows == 0 ? 0 : std::min(130, (556 - (rows - 1) * 9) / rows);
        for (std::size_t k = 0; k < shown.size(); ++k) {
            const PracticeStudy& study = studies[static_cast<std::size_t>(shown[k])];
            const SDL_Rect rect = tall() ? SDL_Rect{16, from + static_cast<int>(k) * (height + 8), 528, height} : SDL_Rect{424 + static_cast<int>(k) % 2 * 420, 100 + static_cast<int>(k) / 2 * (height + 9), 410, height};
            const bool focused = focus_.id == shown[k] && !tall();
            const SDL_Color ink = choice(app, rect, focused);
            const int low = rect.y + height * (tall() ? 72 : 76) / 100;
            if (tall()) {
                const int cats = difficulty(app, study.level, rect.x + rect.w - 20, rect.y + height / 2, 36, ink, t.card);
                const bool begun = [&] { const std::string mine = doneKey(study.id, ""); const auto at = app.settings.coursesDone.lower_bound(mine); return at != app.settings.coursesDone.end() && at->rfind(mine, 0) == 0; }();
                app.gfx.middle(study.name, rect.x + 22, rect.y + (begun ? 34 : height / 2), 40, ink, Align::Left, Title, rect.w - 60 - cats);
            } else {
                app.gfx.middle(study.name, rect.x + 22, rect.y + height * 34 / 100, 44, ink, Align::Left, Title, rect.w - 44);
                difficulty(app, study.level, rect.x + rect.w - 22, low, 36, ink, focused ? t.accent : t.card, true);
            }
            const std::string prefix = doneKey(study.id, "");
            const auto first = app.settings.coursesDone.lower_bound(prefix);
            const auto done = std::count_if(first, app.settings.coursesDone.end(), [&](const std::string& key) { return key.rfind(prefix, 0) == 0; });
            if (done > 0) app.gfx.middle(plural(static_cast<std::size_t>(done), "réussi", "réussis"), rect.x + 22, low, 19, ink, Align::Left, Bold, 170);
            app.zone(rect, shown[k]);
        }
        if (tall()) sheet_.end(app, from + static_cast<int>(shown.size()) * (height + 8));
        footer(app, {{Action::Confirm, "Ouvrir"}, {Action::L, "Thème"}, {Action::Minus, "Trier"}, {Action::Back, "Retour"}}, 424);
        sort_.draw(app);
    }

private:
    static constexpr int Tabs = 4, TabId = 300;
    static constexpr const char* Groups[Tabs] = {"Mats", "Tactique", "Avancé", "Finales"};

    std::vector<int> list(const App& app) const {
        std::vector<int> items;
        for (std::size_t i = 0; i < practiceStudies().size(); ++i) if (std::string(practiceStudies()[i].group) == Groups[tab_]) items.push_back(static_cast<int>(i));
        return SortPanel::order(app, items, [](int i) { return practiceStudies()[static_cast<std::size_t>(i)].level; });
    }

    void open(App& app, int tab) {
        tab_ = tab;
        const std::vector<int> shown = list(app);
        focus_.id = shown.empty() ? TabId + tab : shown.front();
    }

    int tab_ = 0;
    SortPanel sort_;
    Sheet sheet_;
    Focus focus_;
};

class PracticeScreen : public Screen {
public:
    explicit PracticeScreen(const PracticeStudy& study) : study_(study) {}

    const GameRecord* record() const override { return &record_; }

    void update(App& app, const Input& input) override {
        if (!requested_) {
            requested_ = true;
            app.library.requestStudy(study_.id);
        }
        if (chapters_.empty()) {
            chapters_ = app.library.takeStudy();
            if (!chapters_.empty()) {
                // Reprendre au premier exercice qui reste à faire.
                std::size_t first = 0;
                while (first < chapters_.size() && done(app, first)) ++first;
                open(first == chapters_.size() ? 0 : first);
            }
            if (input.action == Action::Back) {
                app.library.cancel();
                app.pop();
            } else if (input.action == Action::Confirm && !app.library.loading()) {
                requested_ = false;
            }
            return;
        }
        if (input.action == Action::Back) {
            if (input.direct || !board_.cancel()) app.leave("Quitter l'exercice ?");
            return;
        }
        // L et R changent d'exercice avant le premier coup ; ensuite, ils parcourent les coups joués.
        if (input.action == Action::L && record_.size() == 0 && index_ > 0) return open(index_ - 1);
        if (input.action == Action::R && record_.size() == 0 && index_ + 1 < chapters_.size()) return open(index_ + 1);
        if (input.action == Action::X && !record_.atEnd()) {
            record_.goTo(record_.size());
            return board_.show(app, record_);
        }
        if (input.action == Action::X) return open(index_);
        if (browse(record_, input.action)) return board_.show(app, record_);
        if (const auto ply = moves_.update(app, input, record_)) record_.goTo(*ply);
        if (input.action == Action::Y) advice_ = !advice_;
        const bool touched = input.tapped && app.hit(input.x, input.y) == NextZone;
        if (result_ != PracticeResult::Ongoing) {
            if (touched || input.action == Action::Confirm) {
                if (result_ == PracticeResult::Failure) return open(index_);
                if (index_ + 1 < chapters_.size()) return open(index_ + 1);
                app.toast("Série terminée !");
                return app.pop();
            }
            return board_.show(app, record_);
        }
        live_.update(record_, app.openings, false);
        const bool mine = record_.size() % 2 == 0;
        const Evaluation* now = live_.position(record_.size());
        if (const auto move = board_.update(app, input, mine && record_.atEnd())) {
            record_.play(*move);
            turnAt_ = app.now();
        } else if (!mine && record_.atEnd() && now != nullptr && now->best && app.now() - turnAt_ > 500) {
            record_.play(*now->best);
        }
        board_.show(app, record_);
        board_.arrow.reset();
        const Evaluation* last = live_.position(record_.size());
        if (advice_ && last != nullptr && record_.size() % 2 == 0 && record_.atEnd()) board_.arrow = last->best;
        result_ = judgeGoal(chapters_[index_].goal, record_, last == nullptr ? std::nullopt : std::optional(last->score));
        if (result_ == PracticeResult::Ongoing) return;
        board_.arrow.reset();
        app.audio.play(result_ == PracticeResult::Success ? "juste" : "faux", 1, 1, 260), app.feel(result_ == PracticeResult::Success ? App::Mood::Happy : App::Mood::Sorry, 260);
        if (result_ == PracticeResult::Success) {
            app.settings.coursesDone.insert(doneKey(study_.id, chapters_[index_].id));
            app.settings.save();
        }
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        const bool ready = !chapters_.empty();
        const bool success = result_ == PracticeResult::Success, failure = result_ == PracticeResult::Failure, mine = record_.size() % 2 == 0;
        board_.draw(app, ready && result_ == PracticeResult::Ongoing);
        const SDL_Rect scene = sceneOf(224);
        const bool failed = !ready && !app.library.loading() && !app.library.error().empty();
        if (!ready) stage(app, scene, failed ? ink::Red : app.theme().stage, failed ? "court/las" : "court/bas", upper(tr(failed ? "Raté" : "Hum...")), failed ? Jaw::Pout : Jaw::Flat);
        else if (success) stage(app, scene, t.accent, "court/joi", upper(tr("Bravo !")));
        else if (failure) stage(app, scene, ink::Red, "court/las", upper(tr("Raté")), Jaw::Pout);
        else stage(app, scene, app.theme().stage, mine ? "court/vus" : "court/bas", upper(tr(mine ? "À vous" : "Hum...")), mine ? Jaw::Grin : Jaw::Flat);

        below(app, 224);
        const SDL_Color ink = panel(app, 224);
        const bool packed = tight(224);
        const int head = tall() ? 250 : 258;
        app.gfx.middle(study_.name, PanelLeft, head, tall() ? 38 : 44, ink, Align::Left, Title, 380);
        if (!ready) {
            app.gfx.paragraph(failed ? app.library.error() : tr("Chargement des exercices..."), PanelLeft, 296, PanelWidth, 20, ink, 120);
            std::vector<Hint> commands{{Action::Back, "Retour"}};
            if (failed) commands.insert(commands.begin(), {Action::Confirm, "Réessayer"});
            return keys(app, commands, failed);
        }
        const PracticeChapter& chapter = chapters_[index_];
        app.gfx.middle(say("{0} sur {1}", {std::to_string(index_ + 1), std::to_string(chapters_.size())}), PanelRight, head, 19, t.soft, Align::Right, Plain, 110);
        const bool kept = done(app, index_);
        if (!packed) app.gfx.middle(chapter.name, PanelLeft, head + (tall() ? 30 : 36), 17, t.soft, Align::Left, Plain, PanelWidth - (kept ? 40 : 0));  // en anglais, tel que publié
        if (kept && !packed) medal(app, "meilleur", {PanelRight - 28, head + (tall() ? 16 : 22), 28, 28});

        const SDL_Rect box{PanelLeft, packed ? 274 : tall() ? 298 : 314, PanelWidth, tall() ? 94 : 100};
        const SDL_Color word = tile(app, box, t.raised);
        app.gfx.middle("Objectif", box.x + 18, box.y + 24, 17, t.soft, Align::Left, Bold, 220);
        app.gfx.middle(record_.at(0).sideToMove == Color::White ? "Vous avez les Blancs" : "Vous avez les Noirs", box.x + box.w - 18, box.y + 24, 17, t.soft, Align::Right, Plain, 230);
        app.gfx.paragraph(goalText(chapter.goal), box.x + 18, box.y + 44, box.w - 36, 21, word, 50);

        std::string text = success ? "Objectif atteint !" : failure ? "Objectif manqué. Réessayez !" : mine ? "À vous de jouer" : "Stockfish réfléchit...";
        if (!success && !failure && mine && chapter.goal.moves > 0) {
            text = say("{0}, coup {1} sur {2}", {text, std::to_string(record_.size() / 2 + 1), std::to_string(chapter.goal.moves)});
        }
        const bool ended = result_ != PracticeResult::Ongoing;
        const int line = box.y + box.h + (tall() ? 22 : 26);
        if (!tall() || !ended) app.gfx.middle(text, PanelLeft, line, 30, success || mine ? t.accent : ink, Align::Left, Title, PanelWidth);
        if (ended) goButton(app, tall() ? KeysTop - 68 : 560, failure ? "Recommencer" : index_ + 1 < chapters_.size() ? "Exercice suivant" : "Terminer", NextZone);
        const int from = line + (tall() ? 18 : 26);
        moves_.view = {PanelLeft - 12, from, PanelWidth + 24, tall() ? ended ? 0 : KeysTop - 6 - from : (ended ? 552 : 624) - from};
        moves_.draw(app, record_);
        if (!record_.atEnd()) return keys(app, {{Action::X, "Dernier coup"}, {Action::L, "Reculer"}, {Action::R, "Avancer"}, {Action::Back, "Quitter"}}, true);
        std::vector<Hint> commands{{Action::X, "Rejouer"}, {Action::Y, advice_ ? "Masquer" : "Aide"}, {Action::L, "Précédent"}, {Action::R, "Suivant"}, {Action::Back, "Quitter"}};
        if (record_.size() > 0) commands = {{Action::L, "Reculer"}, {Action::X, "Rejouer"}, {Action::Y, advice_ ? "Masquer" : "Aide"}, {Action::Back, "Quitter"}};
        keys(app, commands);
    }

private:
    static constexpr int NextZone = 700;

    bool done(const App& app, std::size_t index) const { return app.settings.coursesDone.count(doneKey(study_.id, chapters_[index].id)) > 0; }

    void open(std::size_t index) {
        index_ = index;
        record_ = GameRecord(chapters_[index].start);
        board_ = BoardView();
        board_.flipped = record_.last().sideToMove == Color::Black;
        board_.cursor = board_.flipped ? 52 : 12;
        moves_ = MoveList{};
        result_ = PracticeResult::Ongoing;
        advice_ = false;
    }

    const PracticeStudy& study_;
    std::vector<PracticeChapter> chapters_;
    std::size_t index_ = 0;
    GameRecord record_;
    LiveReview live_;
    BoardView board_;
    MoveList moves_;
    PracticeResult result_ = PracticeResult::Ongoing;
    Uint32 turnAt_ = 0;
    bool requested_ = false, advice_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeStudiesScreen() { return std::make_unique<StudiesScreen>(); }
std::unique_ptr<Screen> makePracticeScreen(const PracticeStudy& study) { return std::make_unique<PracticeScreen>(study); }
