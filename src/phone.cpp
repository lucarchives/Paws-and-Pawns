#include "phone.hpp"

#include "widgets.hpp"

#include <algorithm>
#include <cmath>
#include <set>

void arrange() {
    if (!tall()) {
        SidePanel = {720, 0, 560, 720};
        Content = {424, 100, 830, 558};
        PanelLeft = 748, PanelRight = 1252, PanelWidth = 504, KeysTop = 632;
        place = {};
        return;
    }
    SidePanel = {0, 0, ScreenWidth, 720};
    PanelLeft = 20, PanelRight = ScreenWidth - 20, PanelWidth = PanelRight - PanelLeft;
    place.keys = KeysTop = ScreenHeight - SafeBottom - 84;
    const int rest = place.keys - ScreenWidth;  // ce que laisse l'échiquier
    place.stage = std::clamp(rest - 268, SafeTop + 84, SafeTop + 176);
    place.board = {0, place.stage, ScreenWidth, ScreenWidth};
    Content = {16, SafeTop + 80, ScreenWidth - 32, ScreenHeight - SafeBottom - SafeTop - 80 - 16};
}

SDL_Rect sceneOf(int height) { return {SidePanel.x, 0, SidePanel.w, tall() ? place.stage : height}; }

void share(int lower) {
    if (!tall()) return;
    place.stage = std::clamp(place.keys - ScreenWidth - lower, SafeTop + 84, SafeTop + 260);
    place.board.y = place.stage;
}

void below(App& app, int from) {
    if (!tall()) return;
    const int down = place.board.y + place.board.h - from;
    app.lower(down);
    KeysTop = place.keys - down;
}

void stroke(App& app, const std::vector<SDL_FPoint>& points, float thickness, SDL_Color color) {
    for (std::size_t i = 0; i < points.size(); ++i) {
        app.gfx.circle(static_cast<int>(std::lround(points[i].x)), static_cast<int>(std::lround(points[i].y)), std::max(1, static_cast<int>(std::lround(thickness / 2))), color);
        if (i > 0) app.gfx.line(points[i - 1].x, points[i - 1].y, points[i].x, points[i].y, thickness, color);
    }
}

void chevron(App& app, float x, float y, float size, SDL_Color color, bool left) {
    const float d = left ? -size : size;
    stroke(app, {{x - d / 2, y - size}, {x + d / 2, y}, {x - d / 2, y + size}}, std::max(3.0F, size * 0.46F), color);
}

namespace {

std::vector<SDL_FPoint> arc(float x, float y, float radius, float from, float to) {
    std::vector<SDL_FPoint> points;
    for (int k = 0; k <= 14; ++k) {
        const float angle = from + (to - from) * k / 14;
        points.push_back({x + radius * std::cos(angle), y + radius * std::sin(angle)});
    }
    return points;
}

}  // namespace

// size : la demi-hauteur du dessin.
bool icon(App& app, const std::string& name, float x, float y, float size, SDL_Color ink) {
    static const std::set<std::string> again = {"Rejouer", "Réessayer", "Recommencer", "Revanche", "Départ", "Autre position"};
    static const std::set<std::string> next = {"Avancer", "Suivant", "Rang suivant", "Mois"};
    static const std::set<std::string> previous = {"Retour", "Menu", "Reculer", "Précédent", "Rang précédent", "Bilan", "La partie"};
    static const std::set<std::string> good = {"Terminer", "Continuer", "Valider", "Choisir", "Jouer", "Apprendre", "Deviner"};
    static const std::set<std::string> look = {"Explorer", "Explorateur", "Voir le plateau", "Voir le coup", "Montrer", "Solution", "Plateau", "Aides", "Aide"};
    static const std::set<std::string> chart = {"Bilan complet", "Réciter", "Liste", "Mes parties", "Revoir les ratés", "Terminées", "En cours"};
    const float s = size, w = std::max(3.0F, s * 0.26F);
    if (name.rfind("Annuler", 0) == 0 || name == "Renoncer") {
        std::vector<SDL_FPoint> path{{x - 0.5F * s, y - 0.4F * s}, {x + 0.2F * s, y - 0.4F * s}};
        const auto turn = arc(x + 0.2F * s, y + 0.18F * s, 0.58F * s, -1.5708F, 1.5708F);
        path.insert(path.end(), turn.begin(), turn.end());
        path.push_back({x - 0.45F * s, y + 0.76F * s});
        stroke(app, path, w, ink);
        app.gfx.triangle({x - 1.1F * s, y - 0.4F * s}, {x - 0.4F * s, y - s}, {x - 0.4F * s, y + 0.2F * s}, ink);
    } else if (name == "Retourner") {
        for (const int k : {-1, 1}) {
            stroke(app, {{x + k * 0.55F * s, y - k * 0.85F * s}, {x + k * 0.55F * s, y + k * 0.25F * s}}, w, ink);
            app.gfx.triangle({x + k * 0.55F * s, y + k * s}, {x + k * 0.55F * s - 0.55F * s, y + k * 0.2F * s}, {x + k * 0.55F * s + 0.55F * s, y + k * 0.2F * s}, ink);
        }
    } else if (name == "Abandonner") {
        stroke(app, {{x - 0.62F * s, y - 0.85F * s}, {x - 0.62F * s, y + 0.9F * s}}, w, ink);
        app.gfx.triangle({x - 0.58F * s, y - s}, {x + 0.95F * s, y - 0.35F * s}, {x - 0.58F * s, y + 0.3F * s}, ink);
    } else if (name == "Indice") {  // une ampoule
        app.gfx.circle(static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y - 0.28F * s)), static_cast<int>(std::lround(0.68F * s)), ink);
        app.gfx.fill({static_cast<int>(std::lround(x - 0.32F * s)), static_cast<int>(std::lround(y + 0.2F * s)), static_cast<int>(std::lround(0.64F * s)), static_cast<int>(std::lround(0.36F * s))}, ink);
        app.gfx.fill({static_cast<int>(std::lround(x - 0.32F * s)), static_cast<int>(std::lround(y + 0.68F * s)), static_cast<int>(std::lround(0.64F * s)), std::max(3, static_cast<int>(std::lround(0.2F * s)))}, ink);
    } else if (again.count(name) > 0) {
        stroke(app, arc(x, y, 0.72F * s, -0.7F, 4.4F), w, ink);
        app.gfx.triangle({x + 0.98F * s, y - s}, {x + 0.98F * s, y - 0.12F * s}, {x + 0.12F * s, y - 0.36F * s}, ink);
    } else if (next.count(name) > 0 || name == "Dernier coup") {
        chevron(app, x - (name == "Dernier coup" ? 0.2F * s : 0), y, 0.68F * s, ink);
        if (name == "Dernier coup") stroke(app, {{x + 0.62F * s, y - 0.68F * s}, {x + 0.62F * s, y + 0.68F * s}}, w, ink);
    } else if (previous.count(name) > 0) {
        chevron(app, x, y, 0.68F * s, ink, true);
    } else if (good.count(name) > 0) {
        stroke(app, {{x - 0.75F * s, y + 0.05F * s}, {x - 0.2F * s, y + 0.6F * s}, {x + 0.8F * s, y - 0.55F * s}}, w, ink);
    } else if (look.count(name) > 0) {
        const SDL_Color ground = darkColor(ink) ? app.theme().accent : app.theme().raised;
        eye(app, {static_cast<int>(std::lround(x - 1.25F * s)), static_cast<int>(std::lround(y - 0.92F * s)), static_cast<int>(std::lround(2.5F * s)), static_cast<int>(std::lround(1.84F * s))}, true, ink, ground);
    } else if (name == "Masquer") {
        const SDL_Color ground = darkColor(ink) ? app.theme().accent : app.theme().raised;
        eye(app, {static_cast<int>(std::lround(x - 1.25F * s)), static_cast<int>(std::lround(y - 0.92F * s)), static_cast<int>(std::lround(2.5F * s)), static_cast<int>(std::lround(1.84F * s))}, false, ink, ground);
    } else if (chart.count(name) > 0) {  // trois lignes
        for (int k = -1; k <= 1; ++k) stroke(app, {{x - 0.8F * s, y + k * 0.62F * s}, {x + (k == 0 ? 0.8F : 0.35F) * s, y + k * 0.62F * s}}, w, ink);
    } else if (name == "Flèche") {
        app.gfx.arrow(x - 0.75F * s, y + 0.75F * s, x + 0.8F * s, y - 0.8F * s, w * 1.2F, ink);
    } else if (name == "Nulle") {
        for (const int k : {-1, 1}) stroke(app, {{x - 0.75F * s, y + k * 0.32F * s}, {x + 0.75F * s, y + k * 0.32F * s}}, w, ink);
    } else if (name == "Arrêter" || name == "Oublier" || name == "Quitter" || name == "Fermer") {
        stroke(app, {{x - 0.62F * s, y - 0.62F * s}, {x + 0.62F * s, y + 0.62F * s}}, w, ink);
        stroke(app, {{x + 0.62F * s, y - 0.62F * s}, {x - 0.62F * s, y + 0.62F * s}}, w, ink);
    } else {
        return false;
    }
    return true;
}

int backTop() { return SafeTop + 8; }

namespace {
int wordWidth(App& app, const std::string& word) { return std::min(app.gfx.textWidth(tr(word), 22, Bold), 128); }
}

int besideButton(App& app, const std::string& word) { return shallow() ? 12 + wordWidth(app, word) + 72 + 12 : 20; }

int backButton(App& app, const std::string& word, bool dark, Action action) {
    const Theme& t = app.theme();
    const int y = backTop();
    const SDL_Color ground = dark ? t.raised : t.deep;
    if (word.empty()) {
        app.gfx.circle(48, y + 32, 29, ground);
        chevron(app, 46, y + 32.0F, 11, t.onDeep, true);
        app.actionZone({10, y - 4, 76, 72}, action);
        return 77;
    }
    const int width = wordWidth(app, word);
    const SDL_Rect rect{12, y + 5, width + 72, 54};
    app.gfx.round(rect, 27, ground);
    if (Web) icon(app, word, rect.x + 29.0F, rect.y + 27.0F, 13, t.onDeep);
    else key(app, glyphOf(action), rect.x + 29, rect.y + 27, 15, t.onDeep, ground);
    app.gfx.middle(word, rect.x + 50, rect.y + 27, 22, t.onDeep, Align::Left, Bold, width + 2);
    app.actionZone({rect.x - 4, y - 4, rect.w + 8, 72}, action);
    return rect.x + rect.w;
}

std::vector<Hint> bare(const std::vector<Hint>& items) {
    if (!Web) return items;
    // L'écran a déjà un bouton pour chacune de ces commandes.
    static const std::set<std::string> known = {"Onglet", "Thème", "Famille", "Trier", "Difficulté", "Type de partie", "Commencer", "Continuer"};
    std::vector<Hint> kept;
    for (const Hint& item : items) if (item.first != Action::Confirm && known.count(item.second) == 0) kept.push_back(item);
    return kept;
}

void bigTile(App& app, const BigTile& tile, int id) {
    const SDL_Rect& r = tile.rect;
    const SDL_Color ink = inkOn(app, tile.ground);
    app.gfx.fill(r, tile.ground);
    const bool wide = r.w > 400;
    const int left = r.x + (wide ? 25 : 16);
    float scale = 0;
    if (!tile.cat.empty()) {
        const Gfx::Clipped clipped(app.gfx, r);
        scale = tile.column ? std::min((r.w - 16) / 200.0F, (r.h - (tile.due.empty() ? 56 : 74)) / 204.0F) : std::min(wide ? 0.80F : 0.62F, r.h / 236.0F);
        const float x = tile.column ? r.x + r.w / 2.0F - 100 * scale : r.x + r.w - 200 * scale - (wide ? 18 : 8);
        // Le buste touche le bas de la tuile ; sous un titre centré, les oreilles commencent dessous.
        app.gfx.cat(tile.cat, x, tile.column ? r.y + (tile.due.empty() ? 60 : 76) - 8 * scale : std::max(r.y + 6.0F, r.y + r.h - 236 * scale) - (tile.cat == "camp/hasard" ? 10 : 0), scale, tile.ground);
    }
    const int room = tile.room > 0 ? tile.room : tile.column || tile.cat.empty() ? r.w - 32 : r.w - (left - r.x) - static_cast<int>((wide ? 200 : 150) * scale) - (wide ? 30 : 8);
    if (tile.column) {
        app.gfx.middle(tile.title, r.x + r.w / 2, r.y + 34, 34, ink, Align::Center, Title, r.w - 16);
        if (!tile.due.empty()) app.gfx.middle(tile.due, r.x + r.w / 2, r.y + 62, 17, ink, Align::Center, Bold, r.w - 12);
    } else {
        const int size = wide ? 47 : 39;
        app.gfx.middle(tile.title, left, r.y + (wide ? 44 : 36), size, ink, Align::Left, Title, tile.room > 0 ? tile.room : r.w - (left - r.x) - (wide ? 190 : 12));
        const std::string text = tile.due.empty() ? tile.text : tile.due;
        app.gfx.paragraph(text, left, r.y + (wide ? 72 : 62), std::max(90, room), wide ? 20 : 18, ink, r.h - (wide ? 76 : 66), Align::Left, tile.due.empty() ? Plain : Bold);
    }
    if (id >= 0) app.zone(r, id);
}

void Flick::update(const Input& input, int height) {
    const SDL_Point point{input.x, input.y};
    const float most = static_cast<float>(std::max(0, height - view.h));
    if (input.pressed) speed = 0;
    if (input.held && input.dragY != 0 && SDL_PointInRect(&point, &view)) {
        offset -= input.dragY;
        speed = speed * 0.4F - input.dragY * 0.6F;
    } else if (input.held) {
        speed *= 0.6F;
    } else {
        offset += speed;
        speed = std::abs(speed) < 0.4F ? 0 : speed * 0.95F;
    }
    if (input.wheel != 0) offset -= input.wheel * 60.0F;
    if (std::abs(speed) > 0.5F || input.wheel != 0) lit = 40;
    else if (lit > 0) --lit;
    if (offset < 0 || offset > most) speed = 0;
    offset = std::clamp(offset, 0.0F, most);
}

void Flick::bar(App& app, int height) const {
    if (height <= view.h || lit == 0) return;
    const int size = std::max(36, view.h * view.h / height), y = view.y + static_cast<int>((view.h - size) * offset / (height - view.h));
    app.gfx.fill({view.x + view.w - 5, y, 4, size}, withAlpha(app.theme().onBack, static_cast<Uint8>(std::min(130, lit * 6))));
}

void clippedZone(App& app, const SDL_Rect& rect, const SDL_Rect& view, int id) {
    SDL_Rect seen;
    if (SDL_IntersectRect(&rect, &view, &seen) == SDL_TRUE) app.zone(seen, id);
}

int bottomButtonTop() { return ScreenHeight - SafeBottom - 84; }

void bottomButton(App& app, const std::string& label, int id, bool able) {
    const Theme& t = app.theme();
    const int top = bottomButtonTop();
    const SDL_Rect rect{0, top, ScreenWidth, ScreenHeight - top};
    const SDL_Color ink = tile(app, rect, able ? t.accent : t.raised);
    app.gfx.middle(label, ScreenWidth / 2, top + 42, able ? 47 : 36, ink, Align::Center, Title, ScreenWidth - 40);
    if (able) app.zone(rect, id);
}

int Sheet::begin(App& app, int foot) {
    view = {0, Content.y, ScreenWidth, ScreenHeight - foot - Content.y};
    app.gfx.clip(&view);
    app.sheetView = view;
    offset = std::clamp(offset, 0.0F, static_cast<float>(std::max(0, height - view.h)));
    return view.y - static_cast<int>(offset);
}

void Sheet::end(App& app, int bottom) {
    height = bottom - view.y + static_cast<int>(offset) + (view.y + view.h == ScreenHeight ? SafeBottom + 16 : 10);
    app.gfx.clip(nullptr);
    app.sheetView = {};
    bar(app, height);
}

SDL_Rect cornerTag() { return {ScreenWidth - 16 - 206, backTop() + 2, 206, 60}; }
