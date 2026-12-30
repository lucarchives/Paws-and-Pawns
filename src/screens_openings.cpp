// Choix d'une ouverture et explorateur de variantes.
#include "board_view.hpp"
#include "bots.hpp"
#include "famous_games.hpp"
#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <set>

namespace {

using chess::Color;

int levelOf(const Lesson& lesson) { return ::levelOf(lesson.level); }

// Le plus facile de la famille donne son rang à l'ouverture.
int levelOf(const OpeningFamily& family) {
    int level = 3;
    for (const Variation& variation : family.variations) level = std::min(level, levelOf(*lessonNamed(variation.lesson)));
    return level;
}

std::string numbered(std::size_t ply, const std::string& san) {
    return std::to_string(ply / 2 + 1) + (ply % 2 == 0 ? ". " : "... ") + san;
}

// « Sicilian Defense: Closed, Traditional » : « Closed »
std::string variantName(const std::string& opening) {
    std::string name = openingName(opening);
    const std::size_t colon = name.find(": ");
    if (colon != std::string::npos) name = name.substr(colon + 2);
    return name.substr(0, name.find(','));
}

// Une ouverture dépliée : ses premiers coups, ses leçons, et ce que la base connaît d'autre.
struct Unfolded {
    GameRecord root;
    std::string moves;               // « 1. e4 e5 2. Cf3 »
    std::vector<int> lessons;        // rangs dans family.variations, triés et filtrés
    std::vector<Continuation> others;  // réponses sans leçon
    int lines = 0;
};

Unfolded unfold(const App& app, const OpeningFamily& family) {
    Unfolded result;
    for (const chess::Move& move : chess::parsePgn(family.root).moves) result.root.play(move);
    for (std::size_t ply = 0; ply < result.root.sans().size(); ++ply) {
        result.moves += (ply == 0 ? "" : " ") + (ply % 2 == 0 ? numbered(ply, app.san(result.root.sans()[ply])) : app.san(result.root.sans()[ply]));
    }
    std::vector<chess::Move> taught;
    for (std::size_t i = 0; i < family.variations.size(); ++i) {
        result.lessons.push_back(static_cast<int>(i));
        const std::vector<chess::Move> line = chess::parsePgn(lessonNamed(family.variations[i].lesson)->line).moves;
        taught.push_back(line[result.root.size()]);
    }
    result.lessons = SortPanel::order(app, result.lessons, [&](int i) { return levelOf(*lessonNamed(family.variations[static_cast<std::size_t>(i)].lesson)); });
    for (const Continuation& next : app.openings.continuations(result.root.last())) {
        result.lines += next.lines;
        if (next.opening != nullptr && std::find(taught.begin(), taught.end(), next.move) == taught.end()) result.others.push_back(next);
    }
    return result;
}

// Une leçon dans une liste sombre : sa variante, son coup, sa difficulté.
void variationRow(App& app, const SDL_Rect& rect, const Variation& variation, bool focused) {
    const Theme& t = app.theme();
    const Lesson& lesson = *lessonNamed(variation.lesson);
    const SDL_Color ground = focused ? t.accent : t.raised, ink = tile(app, rect, ground);
    const int middle = rect.y + rect.h / 2;
    int right = rect.x + rect.w - 16;
    right -= difficulty(app, levelOf(lesson), right, middle, 32, ink, ground) + 14;
    // Sue de mémoire, ou à réviser aujourd'hui.
    const auto known = app.revisions.openings().find(lesson.name);
    if (known != app.revisions.openings().end()) {
        eye(app, {right - 42, middle - 13, 42, 26}, known->second.due <= today(), ink, ground);
        right -= 56;
    }
    const std::vector<chess::Move> line = chess::parsePgn(lesson.line).moves;
    GameRecord record;
    for (int i = 0; i <= variation.ply; ++i) record.play(line[static_cast<std::size_t>(i)]);
    const std::string move = numbered(static_cast<std::size_t>(variation.ply), app.san(record.sans().back()));
    const int taken = app.gfx.middle(move, right, middle, 19, focused ? ink : t.soft, Align::Right, Bold, 130);
    app.gfx.middle(variation.name, rect.x + 16, middle, 32, ink, Align::Left, Title, right - taken - rect.x - 32);
}

void otherRow(App& app, const SDL_Rect& rect, const Unfolded& family, int index, bool focused) {
    const Theme& t = app.theme();
    const Continuation& next = family.others[static_cast<std::size_t>(index)];
    const SDL_Color ink = pick(app, rect, focused, t.raisedToo);
    const int width = app.gfx.middle(numbered(family.root.size(), app.san(chess::toSan(family.root.last(), next.move))), rect.x + 14, rect.y + rect.h / 2, 24, ink, Align::Left, Title, 110);
    label(app, variantName(next.opening->name), rect.x + 26 + width, rect.y + rect.h / 2, rect.w - width - 34, 16, ink);
}

// Une ouverture et ses variantes, devant l'échiquier.
class FamilyScreen : public Screen {
public:
    FamilyScreen(const OpeningFamily& family, int selected) : family_(family), selected_(selected) { board_.flipped = family.side == Color::Black; }

    const GameRecord* record() const override { return &record_; }

    void update(App& app, const Input& input) override {
        if (sort_.update(app, input)) {
            unfolded_ = unfold(app, family_);
            selected_ = 0;
            return shown(app);
        }
        if (!ready_) {
            ready_ = true;
            unfolded_ = unfold(app, family_);
            shown(app);
        }
        if (input.action == Action::Back) return app.pop();
        const int count = entries();
        const int touched = input.tapped ? app.hit(input.x, input.y) - EntryZone : -1;
        int chosen = input.action == Action::Confirm ? selected_ : -1;
        if (touched >= 0 && touched < count) {
            if (touched == selected_) chosen = touched;
            selected_ = touched;
        }
        if (input.action == Action::Up && selected_ > 0) --selected_;
        if (input.action == Action::Down && selected_ + 1 < count) ++selected_;
        if (input.action == Action::Left && selected_ > lessons()) --selected_;
        if (input.action == Action::Right && selected_ >= lessons() && selected_ + 1 < count) ++selected_;
        shown(app);
        if (count == 0) return;
        const Lesson& first = *lessonNamed(family_.variations.front().lesson);
        if (input.action == Action::X || (chosen >= lessons() && chosen >= 0)) {
            if (selected_ < lessons()) return app.push(makeExplorerScreen(nullptr, 0, nullptr, unfolded_.root));
            return app.push(makeExplorerScreen(&first, unfolded_.root.size(), &unfolded_.others[static_cast<std::size_t>(selected_ - lessons())].move));
        }
        if (selected_ >= lessons()) return;
        const Lesson& lesson = *lessonNamed(family_.variations[static_cast<std::size_t>(unfolded_.lessons[static_cast<std::size_t>(selected_)])].lesson);
        if (chosen >= 0) return app.push(makeGuideScreen(lesson));
        if (input.action == Action::Y) return app.push(makeLessonScreen(lesson));
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        share(318);
        board_.draw(app, false);
        const std::size_t ply = record_.size();
        stage(app, sceneOf(216), app.theme().stage, "court/lun-rouge", ply == 0 ? upper(tr("Départ")) : numbered(ply - 1, app.san(record_.sans()[ply - 1])));
        below(app, 216);
        const SDL_Color ink = panel(app, 216);
        const int head = tall() ? 244 : 260, width = label(app, family_.name, PanelLeft - 8, head, 296, tall() ? 40 : 52, ink, Title);
        SortPanel::tag(app, {PanelRight - 206, head - 22, 214, 46}, t.raised);
        if (unfolded_.lines > 0 && width < 170) app.gfx.middle(plural(static_cast<std::size_t>(unfolded_.lines), "variante", "variantes"), PanelLeft + width + 4, head + 4, 18, t.soft, Align::Left, Plain, 290 - width);
        int y = tall() ? 272 : 298;
        const int height = rowHeight();
        for (int i = 0; i < lessons(); ++i, y += height + 6) {
            const SDL_Rect rect{PanelLeft - 8, y, PanelWidth + 16, height};
            variationRow(app, rect, family_.variations[static_cast<std::size_t>(unfolded_.lessons[static_cast<std::size_t>(i)])], selected_ == i);
            app.zone(rect, EntryZone + i);
        }
        if (lessons() == 0) y += app.gfx.paragraph("Aucune leçon de cette difficulté ici. Appuyez sur − pour en afficher d'autres.", PanelLeft, y + 4, PanelWidth, 18, ink, 60) + 10;
        if (others() > 0) {
            if (!tall()) app.gfx.middle("Sans leçon, à explorer", PanelLeft - 8, y + 16, 18, t.soft, Align::Left, Bold, PanelWidth);
            y += tall() ? 0 : 34;
            for (int i = 0; i < others(); ++i) {
                const SDL_Rect rect{PanelLeft - 8 + i % 2 * (tall() ? 270 : 262), y + i / 2 * 50, tall() ? 266 : 258, 44};
                otherRow(app, rect, unfolded_, i, selected_ == lessons() + i);
                app.zone(rect, EntryZone + lessons() + i);
            }
        }
        const bool lesson = selected_ < lessons();
        std::vector<Hint> commands{{Action::Confirm, lesson ? "Apprendre" : "Explorer"}, {Action::Minus, "Trier"}, {Action::X, "Explorer"}, {Action::Y, "Réciter"}, {Action::Back, "Retour"}};
        if (!lesson) commands.erase(commands.begin() + 2, commands.begin() + 4);
        if (Web) commands.erase(commands.begin() + 1);  // le bouton Trier est à côté du nom
        keys(app, commands, true);
        sort_.draw(app);
    }

private:
    static constexpr int EntryZone = 700;

    int lessons() const { return static_cast<int>(unfolded_.lessons.size()); }
    // À la verticale, tout tient entre l'échiquier et la barre du bas.
    int roomBelow() const { return place.keys - place.board.y - place.board.h - 62; }
    int rowHeight() const { return !tall() ? 54 : std::clamp((roomBelow() - (unfolded_.others.empty() ? 0 : 50)) / std::max(1, lessons()) - 6, 30, 58); }
    int others() const {
        const int rows = tall() ? std::max(0, (roomBelow() - lessons() * (rowHeight() + 6) + 6) / 50) : std::max(1, (584 - 298 - lessons() * 60 - 34 + 6) / 50);
        return std::min(static_cast<int>(unfolded_.others.size()), rows * 2);
    }
    int entries() const { return lessons() + others(); }

    void shown(App& app) {
        record_ = unfolded_.root;
        board_.arrow.reset();
        if (selected_ < lessons()) {
            const Variation& variation = family_.variations[static_cast<std::size_t>(unfolded_.lessons[static_cast<std::size_t>(selected_)])];
            const std::vector<chess::Move> line = chess::parsePgn(lessonNamed(variation.lesson)->line).moves;
            record_ = GameRecord();
            for (int i = 0; i <= variation.ply; ++i) record_.play(line[static_cast<std::size_t>(i)]);
        } else if (selected_ < entries()) {
            record_.play(unfolded_.others[static_cast<std::size_t>(selected_ - lessons())].move);
        }
        board_.show(app, record_);
    }

    const OpeningFamily& family_;
    Unfolded unfolded_;
    GameRecord record_;
    BoardView board_;
    SortPanel sort_;
    int selected_ = 0;
    bool ready_ = false;
};

// Trois dents en haut de la bouche : les ouvertures de chaque couleur, puis les grands joueurs.
class OpeningsScreen : public Screen {
public:
    void update(App& app, const Input& input) override {
        if (sort_.update(app, input)) return refresh(app);
        if (shown_.empty() && tab_ < 2) refresh(app);
        if (input.action == Action::Back) return app.pop();
        if (input.action == Action::L) return open(app, (tab_ + 2) % 3);
        if (input.action == Action::R) return open(app, (tab_ + 1) % 3);
        const int touched = input.tapped ? app.hit(input.x, input.y) : -1;
        if (touched >= TabId && touched < TabId + 3) return open(app, touched - TabId);
        if (touched == ExplorerId || input.action == Action::X) return app.push(makeExplorerScreen(nullptr));
        if (touched == ReviseId || input.action == Action::Y) {
            if (const Lesson* lesson = lessonToRevise(app)) return app.push(makeLessonScreen(*lesson, true));
            return app.toast(app.revisions.openings().empty() ? "Jouez d'abord une leçon de mémoire : elle reviendra ici" : "Rien à réviser aujourd'hui");
        }
        if (tall()) {
            sheet_.update(input);
            if (touched >= FamilyId && touched < FamilyId + static_cast<int>(shown_.size())) {
                list_.focus = touched - FamilyId;
                unfolded_ = unfold(app, family());
                app.audio.play("valide");
                return app.push(std::make_unique<FamilyScreen>(family(), 0));
            }
            if (tab_ < 2) return;
        }
        if (tab_ == 2) {
            const int chosen = focus_.update(app, input);
            if (chosen >= PlayerId) choosePlayer(app, famousPlayers()[static_cast<std::size_t>(chosen - PlayerId)]);
            return;
        }
        if (touched >= VariantId && !shown_.empty()) return app.push(std::make_unique<FamilyScreen>(family(), touched - VariantId));
        const int before = list_.focus, chosen = list_.update(app, input, static_cast<int>(shown_.size()));
        if (list_.focus != before) unfolded_ = unfold(app, family());
        // Au doigt : une première fois pour voir les variantes, une seconde pour ouvrir.
        if (chosen >= 0 && (!input.tapped || chosen == before)) app.push(std::make_unique<FamilyScreen>(family(), 0));
    }

    void resumed(App& app) override { refresh(app); }

    void draw(App& app) override {
        const Theme& t = app.theme();
        if (shown_.empty() && tab_ < 2) refresh(app);
        if (tall()) return drawTall(app);
        const SDL_Color ink = tile(app, {0, 0, ScreenWidth, ScreenHeight}, t.deep);
        app.gfx.middle("Ouvertures", 40, 58, 70, ink, Align::Left, Title, 400);
        app.gfx.tinted("regard/ouvertures", {462, 16, 192, 76}, t.deep, ink::Cream);
        if (tab_ < 2) SortPanel::tag(app, {960, 28, 280, 50}, t.raised);
        app.gfx.tinted("regard/bouche", {20, 104, 1240, 560}, t.jaw, t.jaw);
        static const char* names[3] = {"Avec les Blancs", "Avec les Noirs", "Grands joueurs"};
        for (int i = 0; i < 3; ++i) {
            const SDL_Rect rect{66 + i * 386, 113, 376, 62};
            const SDL_Color ground = i == tab_ ? t.accent : t.teeth;
            fang(app, rect, ground, 18);
            app.gfx.middle(names[i], rect.x + 188, rect.y + 31, 40, inkOn(app, ground), Align::Center, Title, 348);
            app.zone(rect, TabId + i);
        }
        if (tab_ == 2) drawPlayers(app);
        else drawFamilies(app);

        // Celles du bas : tout explorer, ou réviser.
        const std::size_t due = app.revisions.dueOpenings(today()).size();
        const std::pair<const char*, std::string> low[2] = {
            {"Explorateur libre", plural(app.openings.size(), "ligne", "lignes")},
            {"Réviser", due > 0 ? plural(due, "leçon à réviser", "leçons à réviser") : tr("Rien à réviser aujourd'hui")}};
        for (int i = 0; i < 2; ++i) {
            const SDL_Rect rect{180 + i * 470, 592, 450, 66};
            fang(app, rect, t.teeth, 18, true);
            const SDL_Color word = inkOn(app, t.teeth);
            const int width = app.gfx.middle(low[i].first, rect.x + 26, rect.y + 33, 36, word, Align::Left, Title, 250);
            app.gfx.middle(low[i].second, rect.x + rect.w - 26, rect.y + 34, 17, word, Align::Right, Plain, rect.w - 68 - width);
            app.zone(rect, i == 0 ? ExplorerId : ReviseId);
        }
        std::vector<Hint> commands{{Action::Confirm, "Ouvrir"}, {Action::L, "Onglet"}, {Action::Minus, "Trier"}, {Action::X, "Explorateur"}, {Action::Y, "Réviser"}, {Action::Back, "Retour"}};
        if (tab_ == 2) commands.erase(commands.begin() + 2);
        hints(app, {40, 677, 1200, 28}, Web ? std::vector<Hint>{{Action::Back, "Retour"}} : commands, ink);  // le reste a déjà son bouton
        sort_.draw(app);
    }

private:
    static constexpr int TabId = 400, PlayerId = 500, VariantId = 700, ExplorerId = 1000, ReviseId = 1001, FamilyId = 1100;
    Sheet sheet_;

    void drawTall(App& app) {
        const Theme& t = app.theme();
        title(app, "Ouvertures", 0, 300);
        if (tab_ < 2) SortPanel::tag(app, cornerTag(), t.deep);
        tabs(app, {"Avec les Blancs", "Avec les Noirs", "Grands joueurs"}, tab_, {}, 36, TabId);
        const int foot = SafeBottom + 92;
        const int from = sheet_.begin(app, foot);
        int y = from;
        if (tab_ == 2) {
            const auto& players = famousPlayers();
            for (int i = 0; i < static_cast<int>(players.size()); ++i, y += 104) {
                const FamousPlayer& player = players[static_cast<std::size_t>(i)];
                const SDL_Rect rect{16, y, 528, 96};
                const SDL_Color ink = tile(app, rect, t.card);
                avatar(app, player.key, {rect.x, rect.y, 96, rect.h}, i % 2 == 0 ? app.theme().stage : mix(app.theme().dark, ink::Cream, 0.4F));
                app.gfx.middle(player.name, rect.x + 114, rect.y + 34, 36, ink, Align::Left, Title, 380);
                app.gfx.middle(player.opening, rect.x + 114, rect.y + 67, 19, ink, Align::Left, Plain, 380);
                chevron(app, rect.x + rect.w - 24, rect.y + rect.h / 2.0F, 9, ink);
                app.zone(rect, PlayerId + i);
            }
        } else {
            if (shown_.empty()) y += app.gfx.paragraph("Aucune leçon de cette difficulté ici.", 16, y + 10, 528, 22, t.onBack) + 10;
            for (int i = 0; i < static_cast<int>(shown_.size()); ++i, y += 84) {
                const OpeningFamily& one = openingFamilies()[static_cast<std::size_t>(shown_[static_cast<std::size_t>(i)])];
                const SDL_Rect rect{16, y, 528, 76};
                const SDL_Color ink = tile(app, rect, t.card);
                chevron(app, rect.x + rect.w - 24, rect.y + rect.h / 2.0F, 9, ink);
                const int cats = difficulty(app, levelOf(one), rect.x + rect.w - 46, rect.y + 38, 34, ink, t.card);
                app.gfx.middle(one.name, rect.x + 20, rect.y + 27, 34, ink, Align::Left, Title, rect.w - 86 - cats);
                app.gfx.middle(plural(one.variations.size(), "leçon", "leçons"), rect.x + 20, rect.y + 56, 18, ink, Align::Left, Plain, 300);
                app.zone(rect, FamilyId + i);
            }
        }
        sheet_.end(app, y);
        // En bas : tout explorer, ou réviser.
        const std::size_t due = app.revisions.dueOpenings(today()).size();
        const std::pair<const char*, std::string> low[2] = {
            {"Explorateur libre", plural(app.openings.size(), "ligne", "lignes")},
            {"Réviser", due > 0 ? plural(due, "leçon à réviser", "leçons à réviser") : tr("Rien à réviser aujourd'hui")}};
        for (int i = 0; i < 2; ++i) {
            const SDL_Rect rect{i * ScreenWidth / 2, ScreenHeight - foot, ScreenWidth / 2, foot};
            const SDL_Color word = tile(app, rect, i == 0 ? t.deep : due > 0 ? t.accent : t.raised);
            app.gfx.middle(low[i].first, rect.x + rect.w / 2, rect.y + 32, 32, word, Align::Center, Title, rect.w - 24);
            app.gfx.middle(low[i].second, rect.x + rect.w / 2, rect.y + 64, 17, word, Align::Center, Plain, rect.w - 20);
            app.zone(rect, i == 0 ? ExplorerId : ReviseId);
        }
        backButton(app);
        sort_.draw(app);
    }

    const OpeningFamily& family() const { return openingFamilies()[static_cast<std::size_t>(shown_[static_cast<std::size_t>(list_.focus)])]; }

    void open(App& app, int tab) {
        tab_ = tab;
        list_.reset();
        focus_.id = PlayerId;
        shown_.clear();
        refresh(app);
    }

    void refresh(const App& app) {
        if (tab_ == 2) return;
        const auto& all = openingFamilies();
        const int kept = shown_.empty() || list_.focus >= static_cast<int>(shown_.size()) ? -1 : shown_[static_cast<std::size_t>(list_.focus)];
        std::vector<int> items;
        for (int i = 0; i < static_cast<int>(all.size()); ++i) if ((all[static_cast<std::size_t>(i)].side == Color::White) == (tab_ == 0)) items.push_back(i);
        shown_ = SortPanel::order(app, items, [&](int i) { return levelOf(all[static_cast<std::size_t>(i)]); });
        const auto found = std::find(shown_.begin(), shown_.end(), kept);
        list_.focus = found == shown_.end() ? 0 : static_cast<int>(found - shown_.begin());
        if (list_.view.h > 0) list_.ensureVisible(static_cast<int>(shown_.size()));
        if (!shown_.empty()) unfolded_ = unfold(app, family());
    }

    void choosePlayer(App& app, const FamousPlayer& player) {
        const Lesson& lesson = *lessonNamed(player.opening);
        app.ask(player.name, player.story, {"Apprendre pas à pas", "S'entraîner de mémoire", "Jouer contre son style", "Sa partie célèbre"},
                [&app, &lesson, &player](int choice) {
                    if (choice == 3) return openFamousGame(app, *famousGameOf(player.key));
                    if (choice == 2) {
                        app.settings.bot = playerKey(player.key, PlayerLevels[1]);
                        return app.push(makeBotsScreen());
                    }
                    app.push(choice == 0 ? makeGuideScreen(lesson) : makeLessonScreen(lesson));
                });
    }

    void drawFamilies(App& app) {
        const Theme& t = app.theme();
        const auto& all = openingFamilies();
        const int count = static_cast<int>(shown_.size());
        const SDL_Color word = inkOn(app, t.jaw);
        if (count == 0) {
            app.gfx.paragraph("Aucune leçon de cette difficulté ici. Appuyez sur − pour en afficher d'autres.", 80, 210, 560, 22, word);
            return;
        }
        list_.view = {60, 190, 560, 392};
        list_.itemHeight = 66;
        app.gfx.clip(&list_.view);
        for (int i = 0; i < count; ++i) {
            if (!list_.visible(i)) continue;
            const OpeningFamily& one = all[static_cast<std::size_t>(shown_[static_cast<std::size_t>(i)])];
            const SDL_Rect rect = list_.item(i);
            const bool on = i == list_.focus;
            const SDL_Color ground = on ? t.accent : t.jaw, ink = on ? t.onAccent : word;
            if (on) app.gfx.fill(rect, ground);
            const int cats = difficulty(app, levelOf(one), rect.x + rect.w - 20, rect.y + 29, 38, ink, ground);
            const std::size_t lessons = one.variations.size();
            const int about = lessons > 1 ? app.gfx.middle(plural(lessons, "leçon", "leçons"), rect.x + rect.w - 36 - cats, rect.y + 31, 17, ink, Align::Right, Plain, 90) + 14 : 0;
            app.gfx.middle(one.name, rect.x + 20, rect.y + 29, 42, ink, Align::Left, Title, rect.w - 64 - cats - about);
        }
        app.gfx.clip(nullptr);
        const SDL_Rect row = list_.item(list_.focus);
        const float middle = static_cast<float>(std::clamp(row.y + 29, 212, 560));
        app.gfx.triangle({620, middle - 20}, {642, middle}, {620, middle + 20}, t.accent);

        // Les variantes de l'ouverture choisie.
        const SDL_Rect box{644, 190, 570, 392};
        const SDL_Color ink = tile(app, box, t.deep);
        const int width = app.gfx.middle("Les variantes", 664, 226, 42, ink, Align::Left, Title, 250);
        app.gfx.middle(unfolded_.moves, 1198, 228, 17, t.soft, Align::Right, Plain, 1198 - 664 - width - 16);
        int y = 258, zone = VariantId;
        for (const int i : unfolded_.lessons) {
            const SDL_Rect rect{660, y, 538, 54};
            variationRow(app, rect, family().variations[static_cast<std::size_t>(i)], false);
            app.zone(rect, zone++);
            y += 60;
        }
        if (unfolded_.others.empty()) return;
        app.gfx.middle("Sans leçon, à explorer", 664, y + 16, 17, t.soft, Align::Left, Plain, 530);
        y += 34;
        for (int i = 0; i < static_cast<int>(unfolded_.others.size()) && y + i / 2 * 50 + 44 <= box.y + box.h - 8; ++i) {
            const SDL_Rect rect{660 + i % 2 * 271, y + i / 2 * 50, 267, 44};
            otherRow(app, rect, unfolded_, i, false);
            app.zone(rect, zone++);
        }
    }

    void drawPlayers(App& app) {
        const auto& players = famousPlayers();
        for (int i = 0; i < static_cast<int>(players.size()); ++i) {
            const SDL_Rect rect{60 + i % 4 * 290, 190 + i / 4 * 99, 284, 93};
            const FamousPlayer& player = players[static_cast<std::size_t>(i)];
            const bool focused = focus_.id == PlayerId + i;
            const SDL_Color ink = choice(app, rect, focused);
            avatar(app, player.key, {rect.x, rect.y, 90, rect.h}, focused ? ink::Cream : (i / 4 + i) % 2 == 0 ? app.theme().stage : mix(app.theme().dark, ink::Cream, 0.4F));
            const int used = app.gfx.paragraph(player.name, rect.x + 100, rect.y + 8, 176, 26, ink, 48, Align::Left, Title);
            app.gfx.paragraph(player.opening, rect.x + 100, rect.y + 12 + used, 176, 15, ink, 78 - used);
            app.zone(rect, PlayerId + i);
        }
    }

    Focus focus_{PlayerId};
    ScrollList list_;
    SortPanel sort_;
    std::vector<int> shown_;  // ouvertures affichées
    Unfolded unfolded_;
    int tab_ = 0;
};

// Visite guidée : un coup, une explication. Quand vient le tour de l'adversaire, on choisit
// sa réponse à sa place : la sienne dans la leçon, ou une autre, qui montre sa variante.
class GuideScreen : public Screen {
public:
    explicit GuideScreen(const Lesson& lesson) : lesson_(lesson) {
        for (const chess::Move& move : chess::parsePgn(lesson.line).moves) record_.play(move);
        record_.goTo(0);
        board_.flipped = lesson.side == Color::Black;
    }

    const GameRecord* record() const override { return &record_; }

    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) {
            if (asking_) return ask(app, false);
            return app.leave("Quitter la leçon ?");
        }
        if (input.action == Action::X) return app.push(makeExplorerScreen(&lesson_, record_.view()));
        if (input.action == Action::Minus) return recite(app);
        if (input.action == Action::Y) board_.flipped = !board_.flipped;
        if (asking_) {
            const std::size_t before = record_.view();
            if (browse(record_, input.action) && record_.view() != before) ask(app, false);
            else if (const int chosen = list_.update(app, input, static_cast<int>(replies_.size())); chosen >= 0) reply(app, replies_[static_cast<std::size_t>(chosen)].move);
            else if (const auto move = board_.update(app, input, true, false)) reply(app, *move);
            if (asking_ && !replies_.empty()) board_.arrow = replies_[static_cast<std::size_t>(list_.focus)].move;
            return board_.show(app, record_);
        }
        const bool next = input.action == Action::Confirm || (input.tapped && app.hit(input.x, input.y) == NextZone);
        if (next && record_.atEnd()) return recite(app);
        if (next && theirs()) return ask(app, true);
        if (next) record_.next();
        else if (browse(record_, input.action)) {}
        else if (const auto ply = moves_.update(app, input, record_)) record_.goTo(*ply);
        else if (theirs()) {
            // Jouer directement sur l'échiquier pour l'adversaire marche aussi.
            if (const auto move = board_.update(app, input, true, false)) reply(app, *move);
        }
        board_.show(app, record_);
    }

    void draw(App& app) override {
        asking_ ? drawReplies(app) : drawStep(app);
    }

private:
    static constexpr int NextZone = 700;

    bool theirs() const { return !record_.atEnd() && record_.shown().sideToMove != lesson_.side; }

    void recite(App& app) {
        auto recital = makeLessonScreen(lesson_);
        recital->onDone = onDone;
        app.replace(std::move(recital));
    }

    void ask(App& app, bool on) {
        asking_ = on;
        board_.arrow.reset();
        if (!on) return;
        // Celle de la leçon d'abord, puis les plus répertoriées.
        const chess::Move own = record_.moves()[record_.view()];
        replies_ = app.openings.continuations(record_.shown());
        const auto found = std::find_if(replies_.begin(), replies_.end(), [&](const Continuation& one) { return one.move == own; });
        if (found == replies_.end()) replies_.insert(replies_.begin(), Continuation{own, 0, nullptr});
        else std::rotate(replies_.begin(), found, found + 1);
        list_.reset();
    }

    void reply(App& app, const chess::Move& move) {
        seen_.insert(std::to_string(record_.view()) + chess::toUci(move));
        const bool own = move == record_.moves()[record_.view()];
        if (own) {
            ask(app, false);
            record_.next();
        } else {
            app.push(makeExplorerScreen(&lesson_, record_.view(), &move));
        }
    }

    void drawReplies(App& app) {
        const Theme& t = app.theme();
        share(354);
        board_.draw(app, true);
        const bool white = record_.shown().sideToMove == Color::White;
        stage(app, sceneOf(196), app.theme().foe, "court/cote", upper(tr("Et lui ?")));
        below(app, 196);
        const SDL_Color ink = panel(app, 196);
        const bool packed = tight(196);
        app.gfx.middle(white ? "À la place des Blancs" : "À la place des Noirs", PanelLeft - 8, tall() ? 222 : 232, tall() ? 36 : 44, ink, Align::Left, Title, PanelWidth);
        if (!packed) app.gfx.middle("Chaque réponse ouvre sa variante.", PanelLeft - 8, tall() ? 252 : 270, 19, t.soft, Align::Left, Plain, PanelWidth);
        const int from = packed ? 246 : tall() ? 272 : 292;
        list_.view = {PanelLeft - 8, from, PanelWidth + 16, KeysTop - 8 - from};
        list_.itemHeight = 67;
        app.gfx.clip(&list_.view);
        for (int i = 0; i < static_cast<int>(replies_.size()); ++i) {
            if (!list_.visible(i)) continue;
            const Continuation& one = replies_[static_cast<std::size_t>(i)];
            const SDL_Rect rect = list_.item(i);
            const bool focused = i == list_.focus;
            const SDL_Color ground = focused ? t.accent : t.raised, word = tile(app, rect, ground);
            const int middle = rect.y + rect.h / 2;
            app.gfx.middle(app.san(chess::toSan(record_.shown(), one.move)), rect.x + 18, middle, 36, word, Align::Left, Title, 92);
            const std::string name = one.opening == nullptr ? tr("Vers d'autres variantes") : variantName(one.opening->name);
            int right = rect.x + rect.w - 16;
            if (seen_.count(std::to_string(record_.view()) + chess::toUci(one.move)) > 0) {
                eye(app, {right - 42, middle - 13, 42, 26}, true, word, ground);
                right -= 54;
            }
            right -= app.gfx.middle(i == 0 ? "la leçon" : "à explorer", right, middle, 17, focused ? word : t.soft, Align::Right, Plain, 110) + 12;
            app.gfx.middle(name, rect.x + 122, middle, 20, word, Align::Left, Bold, right - rect.x - 122);
        }
        app.gfx.clip(nullptr);
        list_.drawBar(app, static_cast<int>(replies_.size()), true);
        keys(app, {{Action::Confirm, "Jouer"}, {Action::L, "Reculer"}, {Action::X, "Explorer"}, {Action::Y, "Retourner"}, {Action::Back, "Retour"}}, true);
    }

    void drawStep(App& app) {
        const Theme& t = app.theme();
        const std::size_t ply = record_.view(), total = record_.moves().size();
        share(354);
        board_.draw(app, theirs());
        const bool mine = ply > 0 && (ply % 2 == 1) == (lesson_.side == Color::White);
        const std::string word = ply == 0 ? upper(tr("Départ")) : numbered(ply - 1, app.san(record_.sans()[ply - 1]));
        stage(app, sceneOf(250), ply == 0 || mine ? app.theme().stage : app.theme().foe, ply == 0 || mine ? "court/lun-rouge" : "court/cote", word);

        below(app, 250);
        const SDL_Color ink = panel(app, 250);
        const int head = tall() ? 276 : 286;
        const std::string where = ply == 0 ? tr("Introduction") : say("Coup {0} sur {1}", {std::to_string(ply), std::to_string(total)});
        const int width = app.gfx.middle(where, PanelRight, head + 2, 18, t.soft, Align::Right, Plain, 150);
        app.gfx.middle(lesson_.name, PanelLeft, head, tall() ? 38 : 44, ink, Align::Left, Title, PanelWidth - width - 20);
        progress(app, {PanelLeft, head + (tall() ? 26 : 32), PanelWidth, 8}, static_cast<int>(ply), static_cast<int>(total), t.accent, t.raised);
        int y = head + (tall() ? 44 : 54);
        const int foot = tall() ? KeysTop - 8 - (theirs() && ply > 0 ? 84 : 68) : ply == total ? 556 : 474;
        const SDL_Rect go{PanelLeft, foot, PanelWidth, tall() ? KeysTop - 8 - foot : ply == total ? 66 : 84};
        const auto section = [&](const std::string& heading, const std::string& text, SDL_Color color, int room) {
            if (tall()) room = std::min(room, go.y - 6 - y - 28);
            if (room < 24) return;  // pas la place : l'essentiel d'abord
            app.gfx.middle(heading, PanelLeft, y + 12, 26, color, Align::Left, Title, PanelWidth);
            y += 28;
            y += app.gfx.paragraph(text, PanelLeft, y, PanelWidth, 17, ink, room) + 6;
        };
        if (ply == 0) {
            section("L'idée", lesson_.idea, t.accent, tall() ? 160 : 80);
        } else if (ply < total) {
            app.gfx.paragraph(lesson_.notes[ply - 1], PanelLeft, y, PanelWidth, 21, ink, go.y - y - 10);
        } else {
            if (!tall()) y += app.gfx.paragraph(lesson_.notes[ply - 1], PanelLeft, y, PanelWidth, 18, ink, 48) + 4;
            section("Et ensuite ?", lesson_.plan, t.accent, 64);
            section("Piège à éviter", lesson_.trap, rgb(0xff7a63), 46);
        }

        const bool other = theirs() && ply > 0;
        const SDL_Color verb = tile(app, go, other ? t.raised : t.accent);
        const int middle = go.y + go.h / 2;
        if (other) {
            const std::size_t known = app.openings.continuations(record_.shown()).size();
            app.gfx.middle(record_.shown().sideToMove == Color::White ? "Aux Blancs de répondre" : "Aux Noirs de répondre", go.x + 20, go.y + 32, 34, verb, Align::Left, Title, go.w - 100);
            app.gfx.middle(known > 1 ? say("{0}, à vous de choisir", {plural(known, "réponse connue", "réponses connues")}) : tr("Une seule réponse connue"), go.x + 20, go.y + 62, 18, t.soft, Align::Left, Plain, go.w - 100);
        } else {
            app.gfx.middle(ply == 0 ? "Commencer" : ply == total ? "À vous : jouez-la de mémoire" : "Coup suivant", go.x + 20, middle, 38, verb, Align::Left, Title, go.w - 100);
        }
        key(app, "A", go.x + go.w - 44, middle, 20, other ? t.accent : t.deep, other ? t.onAccent : t.onDeep);
        app.zone(go, NextZone);
        moves_.view = {PanelLeft - 12, go.y + go.h + 6, PanelWidth + 24, std::max(0, 624 - go.y - go.h - 6)};
        if (tall()) moves_.view = {};
        else if (ply > 0 && ply < total) moves_.draw(app, record_);
        keys(app, {{Action::Confirm, "Suivant"}, {Action::L, "Reculer"}, {Action::R, "Avancer"}, {Action::X, "Explorer"}, {Action::Minus, "Réciter"}, {Action::Back, "Quitter"}}, true);
    }

    const Lesson& lesson_;
    GameRecord record_;
    std::vector<Continuation> replies_;
    std::set<std::string> seen_;  // réponses déjà visitées
    ScrollList list_;
    BoardView board_;
    MoveList moves_;
    bool asking_ = false;
};

class ExplorerScreen : public Screen {
public:
    // reply : une autre réponse que celle de la leçon, jouée à partir de ply.
    ExplorerScreen(const Lesson* lesson, std::size_t ply, const chess::Move* reply, GameRecord from) : lesson_(lesson), record_(std::move(from)) {
        if (lesson_ == nullptr) return;
        for (const chess::Move& move : chess::parsePgn(lesson_->line).moves) record_.play(move);
        record_.goTo(ply);
        if (reply != nullptr) play(*reply);
        board_.flipped = lesson_->side == Color::Black;
    }

    void update(App& app, const Input& input) override {
        if (input.action == Action::Back) {
            if (!board_.cancel()) app.pop();
            return;
        }
        if (browse(record_, input.action)) return board_.show(app, record_);
        if (input.action == Action::Y) board_.flipped = !board_.flipped;
        if (input.action == Action::Minus) onBoard_ = !onBoard_;
        if (input.action == Action::X) {
            record_ = GameRecord();
            lesson_ = nullptr;
            list_.reset();
        }
        if (const auto ply = moves_.update(app, input, record_)) record_.goTo(*ply);
        refresh(app);
        const int chosen = list_.update(app, input, static_cast<int>(options_.size()), !onBoard_);
        if (chosen >= 0) play(options_[chosen].move);
        else if (const auto move = board_.update(app, input, true, onBoard_)) play(*move);
        board_.show(app, record_);
        refresh(app);
    }

    void draw(App& app) override {
        const Theme& t = app.theme();
        refresh(app);
        share(tall() ? 318 : 354);
        board_.draw(app, onBoard_ && !Web);
        const Opening* opening = openingOf(app, record_);
        const std::size_t ply = record_.view();
        stage(app, sceneOf(190), app.theme().stage, options_.empty() ? "court/loin" : "court/vus",
              ply == 0 ? upper(tr("À vous")) : numbered(ply - 1, app.san(record_.sans()[ply - 1])));
        below(app, 190);
        const SDL_Color ink = panel(app, 190);
        const bool packed = tight(190);
        app.gfx.middle(opening == nullptr ? "Position de départ" : openingName(opening->name), PanelLeft - 8, packed ? 212 : 222, packed ? 32 : 38, ink, Align::Left, Title, PanelWidth + 16);
        if (!packed) app.gfx.middle(options_.empty() ? "Fin des coups connus : à vous d'inventer la suite" : tall() ? plural(options_.size(), "réponse connue", "réponses connues") : say("{0}. À droite, les variantes", {plural(options_.size(), "réponse connue", "réponses connues")}),
                       PanelLeft - 8, 257, 18, t.soft, Align::Left, Plain, PanelWidth + 16);
        const int from = packed ? 234 : 276;
        list_.view = {PanelLeft - 8, from, PanelWidth + 16, !tall() ? 268 : KeysTop - (packed ? 6 : 58) - from};
        list_.itemHeight = 68;
        int most = 1;
        for (const Continuation& one : options_) most = std::max(most, one.lines);
        app.gfx.clip(&list_.view);
        for (int i = 0; i < static_cast<int>(options_.size()); ++i) {
            if (!list_.visible(i)) continue;
            const Continuation& one = options_[static_cast<std::size_t>(i)];
            const SDL_Rect rect = list_.item(i);
            const bool focused = !onBoard_ && i == list_.focus;
            const SDL_Color word = pick(app, rect, focused, t.raised);
            app.gfx.middle(app.san(chess::toSan(record_.shown(), one.move)), rect.x + 18, rect.y + 28, 38, word, Align::Left, Title, 92);
            const int width = app.gfx.middle(std::to_string(one.lines), rect.x + rect.w - 18, rect.y + 28, 21, word, Align::Right, Bold);
            app.gfx.middle(one.opening == nullptr ? "Vers d'autres variantes" : openingName(one.opening->name), rect.x + 122, rect.y + 28, 19, word, Align::Left, Bold, rect.w - 156 - width);
            app.gfx.fill({rect.x, rect.y + rect.h - 7, std::max(4, rect.w * one.lines / most), 7}, focused ? word : t.soft);
        }
        app.gfx.clip(nullptr);
        list_.drawBar(app, static_cast<int>(options_.size()), true);
        if (options_.empty()) app.gfx.paragraph(lesson_ != nullptr ? lesson_->idea : "Aucun coup connu à partir d'ici", PanelLeft - 8, from + 14, PanelWidth + 16, 20, ink, tall() ? list_.view.h - 14 : 200);
        moves_.view = {PanelLeft - 12, KeysTop - (tall() ? 54 : 82), PanelWidth + 24, packed ? 0 : tall() ? 50 : 76};
        moves_.draw(app, record_);
        if (Web) keys(app, {{Action::L, "Reculer"}, {record_.atEnd() ? Action::None : Action::R, "Avancer"}, {Action::X, "Départ"}, {Action::Y, "Retourner"}, {Action::Back, "Retour"}}, false);
        else keys(app, {{Action::Confirm, "Jouer"}, {Action::L, "Reculer"}, {Action::Minus, onBoard_ ? "Liste" : "Plateau"}, {Action::X, "Départ"}, {Action::Y, "Retourner"}, {Action::Back, "Retour"}}, true);
    }

private:
    void play(const chess::Move& move) {
        if (!record_.atEnd() && record_.moves()[record_.view()] == move) {
            record_.next();
            return;
        }
        record_.truncateToView();
        record_.play(move);
    }

    void refresh(const App& app) {
        const std::string& key = record_.keyAt(record_.view());
        if (key == key_) return;
        key_ = key;
        options_ = app.openings.continuations(record_.shown());
        list_.reset();
        // Dans une leçon, la suite de la variante est présélectionnée.
        for (int i = 0; !record_.atEnd() && i < static_cast<int>(options_.size()); ++i) {
            if (options_[i].move == record_.moves()[record_.view()]) list_.focus = i;
        }
        if (!options_.empty() && list_.view.h > 0) list_.ensureVisible(static_cast<int>(options_.size()));
    }

    const Lesson* lesson_;
    GameRecord record_;
    BoardView board_;
    MoveList moves_;
    ScrollList list_;
    std::vector<Continuation> options_;
    std::string key_;
    bool onBoard_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeOpeningsScreen() { return std::make_unique<OpeningsScreen>(); }
std::unique_ptr<Screen> makeGuideScreen(const Lesson& lesson) { return std::make_unique<GuideScreen>(lesson); }
std::unique_ptr<Screen> makeExplorerScreen(const Lesson* lesson, std::size_t ply, const chess::Move* reply, GameRecord from) {
    return std::make_unique<ExplorerScreen>(lesson, ply, reply, std::move(from));
}
