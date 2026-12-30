#include "passage.hpp"

#include "screens.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr float Large = 860, Light = 340;  // durées, en millisecondes
constexpr float Swap = 0.34F;              // l'instant où il a les yeux fermés et la bouche presque close
constexpr float ColumnLeft = 26, ColumnRight = 374, HomeLeft = 34, HomeRight = 830;
constexpr float Unit = (ColumnRight - ColumnLeft) / 184, ColumnX = ColumnLeft - 8 * Unit, ColumnY = 4 * Unit;

float seg(float t, float from, float to) { return std::clamp((t - from) / (to - from), 0.0F, 1.0F); }
float mix(float a, float b, float k) { return a + (b - a) * k; }
float smooth(float t) { return t * t * t * (t * (6 * t - 15) + 10); }
// Rien ne prend d'élan ni ne rebondit : chaque chose ne va que dans un sens, sinon on croit voir le mouvement deux fois.
float start(float t) { return t * t; }
float settle(float t) { const float u = 1 - t; return 1 - u * u * u; }  // arrive vite et se pose

// Un point du dessin, dans le corps tel qu'il est à cet instant.
struct Seat {
    float left, right;
    SDL_FPoint operator()(float x, float y, float from, float to) const {
        return {left + (x - from) * (right - left) / (to - from), y};
    }
};

// Le même nombre de points pour deux tracés faits des mêmes commandes, quelle que soit leur taille.
std::vector<Drawing::Point> sampled(const Drawing::Layer& layer, std::size_t path) {
    const auto& points = layer.outline[path];
    std::vector<Drawing::Point> result{points.front()};
    int from = 0;
    for (const int knot : layer.knots[path]) {
        const int steps = knot - from > 1 ? 12 : 1;
        for (int i = 1; i <= steps; ++i) {
            const float at = from + (knot - from) * static_cast<float>(i) / steps;
            const int low = std::min(static_cast<int>(at), knot - 1);
            const auto &a = points[low], &b = points[low + 1];
            result.push_back({mix(a.x, b.x, at - low), mix(a.y, b.y, at - low)});
        }
        from = knot;
    }
    return result;
}

// Ce que les deux chats ont en commun, dans le même ordre : le corps, les oreilles, les rayures, puis le nez.
struct Coat {
    std::vector<const Drawing::Layer*> stripes, ears;
    const Drawing::Layer *skin, *nose;
    explicit Coat(const Drawing& cat) : skin(&cat.layers.front()), nose(&cat.layers.back()) {
        for (const Drawing::Layer& layer : cat.layers) {
            if (layer.kind == 'S') ears.push_back(&layer);
            else if (layer.kind == 'F' && layer.color.r == ink::Stripe.r && layer.color.g == ink::Stripe.g) stripes.push_back(&layer);
        }
    }
};

// Du chat du menu (0) à celui des pages (1).
std::vector<SDL_FPoint> between(const Drawing::Layer& home, const Drawing::Layer& page, std::size_t path, float shape, const Seat& seat) {
    const auto a = sampled(home, path), b = sampled(page, path);
    std::vector<SDL_FPoint> result;
    for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        const SDL_FPoint p = seat(a[i].x, a[i].y, HomeLeft, HomeRight), q = seat(ColumnX + b[i].x * Unit, ColumnY + b[i].y * Unit, ColumnLeft, ColumnRight);
        result.push_back({mix(p.x, q.x, shape), mix(p.y, q.y, shape)});
    }
    return result;
}

// Un triangle aux coins arrondis.
std::vector<SDL_FPoint> rounded(const std::vector<SDL_FPoint>& corners, float radius) {
    std::vector<SDL_FPoint> result;
    float area = 0;
    for (std::size_t i = 0; i < 3; ++i) area += corners[i].x * corners[(i + 1) % 3].y - corners[(i + 1) % 3].x * corners[i].y;
    const float turn = area > 0 ? 1.0F : -1.0F;
    for (std::size_t i = 0; i < 3; ++i) {
        const SDL_FPoint before = corners[(i + 2) % 3], at = corners[i], after = corners[(i + 1) % 3];
        float a = std::atan2(-(at.x - before.x) * turn, (at.y - before.y) * turn), b = std::atan2(-(after.x - at.x) * turn, (after.y - at.y) * turn);
        while ((b - a) * turn < 0) b += 6.2831853F * turn;
        for (int k = 0; k <= 6; ++k) result.push_back({at.x + radius * std::cos(a + (b - a) * k / 6), at.y + radius * std::sin(a + (b - a) * k / 6)});
    }
    return result;
}

std::vector<SDL_FPoint> disc(SDL_FPoint middle, float radius) {
    std::vector<SDL_FPoint> result;
    for (int i = 0; i < 64; ++i) result.push_back({middle.x + radius * std::cos(6.2831853F * i / 64), middle.y + radius * std::sin(6.2831853F * i / 64)});
    return result;
}

struct Eye { float x, y, radius; };
Eye eyeOf(const Pose& pose, int side) {
    if (pose.home) return {side == 0 ? 262.0F : 602.0F, pose.glasses ? 290.0F : 282.0F, pose.glasses ? 68.0F : 86.0F};
    if (pose.glasses) return {ColumnX + (side == 0 ? 58 : 142) * Unit, ColumnY + 148 * Unit, 24 * Unit};
    return {ColumnX + (side == 0 ? 60 : 140) * Unit, ColumnY + 142 * Unit, 30 * Unit};
}

}  // namespace

Passage::Rows Passage::rows(App& app, const Pose& pose, int from) {
    std::vector<std::pair<int, int>> bands;
    if (pose.home) {
        int top = 0;
        for (const int cut : pose.cuts) {
            if (cut > top + 4 && cut < ScreenHeight - 4) bands.emplace_back(top, cut), top = cut;
        }
        bands.emplace_back(top, ScreenHeight);
        from = 864;
    } else {
        const auto& used = from > 0 ? app.gfx.rightRows : app.gfx.allRows;
        for (int y = 0; y < ScreenHeight; ++y) {
            if (!used[y]) continue;
            const int top = y;
            while (y < ScreenHeight && used[y]) ++y;
            // Un filet de moins de quatre pixels, ou une rangée minuscule, ne se détache pas.
            if (!bands.empty() && (top - bands.back().second < 4 || y - top < 8)) bands.back().second = y;
            else bands.emplace_back(top, y);
        }
    }
    Rows result;
    for (const auto& [top, bottom] : bands) result.push_back({from, top, ScreenWidth - from, bottom - top});
    return result;
}

void Passage::leave(App& app) {
    running_ = false;
    first_ = app.gfx.paper(0);
    if (!first_) return;
    app.pose = {};
    app.motion.still = true;  // chaque chose à sa place, jauges pleines ; il n'y a de passage que si elle bougeait
    app.gfx.begin();
    app.paint();
    app.motion.still = false;
    app.gfx.screen();
    old_ = app.pose;
    oldRows_ = rows(app, old_, 400);
    oldAll_ = rows(app, old_, 0);
}

void Passage::enter(bool back) {
    running_ = first_;
    back_ = back;
    age_ = 0;
}

void Passage::arrived(App& app) {
    now_ = app.pose;
    newRows_ = rows(app, now_, 400);
    newAll_ = rows(app, now_, 0);
}

// À la verticale : la page suivante arrive par la droite et couvre l'autre, qui recule un peu. Au retour, l'inverse.
void Passage::slide(App& app, float t) const {
    const float go = Motion::ease(t), w = static_cast<float>(ScreenWidth), h = static_cast<float>(ScreenHeight);
    const float below = back_ ? -0.3F * w * (1 - go) : -0.3F * w * go, above = back_ ? w * go : w * (1 - go);
    app.gfx.scrap(back_ ? 1 : 0, {0, 0, w, h}, {below, 0, w, h});
    app.gfx.fill({0, 0, ScreenWidth, ScreenHeight}, withAlpha(ink::Night, static_cast<Uint8>(90 * (back_ ? 1 - go : go))));
    app.gfx.scrap(back_ ? 0 : 1, {0, 0, w, h}, {above, 0, w, h});
}

void Passage::draw(App& app, Uint32 now) {
    // La première image d'une page peut être longue à préparer : le mouvement ne commence qu'ensuite, et n'en saute aucune.
    if (!first_) age_ += std::min<Uint32>(now - last_, 34);
    first_ = false;
    last_ = now;
    const bool menu = old_.home || now_.home;
    const float t = age_ / (tall() ? 300 : menu ? Large : Light);
    if (t >= 1) {
        running_ = false;
        return app.gfx.scrap(1, {0, 0, ScreenWidth, ScreenHeight}, {0, 0, ScreenWidth, ScreenHeight});
    }
    if (tall()) slide(app, t);
    else if (menu) large(app, t);
    else light(app, t);
}

void Passage::body(App& app, float t, float left, float right, float shape) const {
    const Drawing *home = app.gfx.drawing("accueil/normal"), *page = app.gfx.drawing("chat/vus");
    if (home == nullptr || page == nullptr) return;
    const Theme& theme = app.theme();
    const SDL_Color ear = app.gfx.earOn(theme.back);
    const Seat seat{left, right};
    const Coat a(*home), b(*page);
    std::vector<SDL_FPoint> skin = between(*a.skin, *b.skin, 0, shape, seat);
    for (SDL_FPoint& point : skin) if (point.y > 600) point.y = ScreenHeight + 40;
    app.gfx.star(skin, {(left + right) / 2, ScreenHeight - 260.0F}, theme.cat);
    // Le haut du crâne au-dessus d'une abscisse : les rayures s'y arrêtent.
    const auto skull = [&skin](float x) {
        float top = ScreenHeight;
        for (std::size_t i = 0; i + 1 < skin.size(); ++i) {
            const SDL_FPoint a = skin[i], b = skin[i + 1];
            if ((a.x <= x) == (b.x <= x) || a.x == b.x) continue;
            top = std::min(top, mix(a.y, b.y, (x - a.x) / (b.x - a.x)));
        }
        return top;
    };
    for (std::size_t i = 0; i < a.ears.size(); ++i) {  // l'intérieur des oreilles
        std::vector<SDL_FPoint> corners = between(*a.ears[i], *b.ears[i], 0, shape, seat);
        corners.resize(3);
        app.gfx.polygon(rounded(corners, mix(10, 3 * Unit, shape)), ear);
    }
    for (std::size_t i = 0; i < a.stripes.size(); ++i) {
        for (std::size_t path = 0; path < a.stripes[i]->knots.size(); ++path) {
            std::vector<SDL_FPoint> stripe = between(*a.stripes[i], *b.stripes[i], path, shape, seat);
            SDL_FPoint middle{0, 0};
            for (SDL_FPoint& point : stripe) {
                point.x = std::clamp(point.x, left, right);
                if (point.x > left + 1 && point.x < right - 1) point.y = std::max(point.y, skull(point.x));
                middle.x += point.x / stripe.size();
                middle.y += point.y / stripe.size();
            }
            app.gfx.star(stripe, middle, theme.stripe);
        }
    }
    const std::vector<SDL_FPoint> nose = between(*a.nose, *b.nose, 0, shape, seat);
    app.gfx.star(nose, {nose.front().x + (right - left) * 0.03F, (nose[0].y + nose[nose.size() / 2].y) / 2}, ear);
}

// Les lunettes des leçons tombent quand il part, et reviennent d'en haut.
void Passage::glasses(App& app, float t, float left) const {
    for (const bool leaving : {true, false}) {
        const Pose& pose = leaving ? old_ : now_;
        if (!pose.home || pose.worn.empty()) continue;
        const float drop = leaving ? 1100 * seg(t, 0.02F, 0.60F) * seg(t, 0.02F, 0.60F) : -420 * (1 - settle(seg(t, 0.62F, 0.98F)));
        if (drop < 720) drawThing(app, pose.worn, 0, drop, 1);
    }
    if (old_.glasses && now_.glasses) return;  // il les garde : voir eyes()
    const float drop = old_.glasses ? 1100 * seg(t, 0.02F, 0.60F) * seg(t, 0.02F, 0.60F) : now_.glasses ? -420 * (1 - settle(seg(t, 0.62F, 0.98F))) : 2000;
    if (drop >= 720) return;
    if (old_.glasses ? old_.home : now_.home) app.gfx.cat("accueil/monture", 0, drop, 1, app.theme().back);
    else app.gfx.cat("chat/monture", ColumnX + left - ColumnLeft, ColumnY + drop, Unit, app.theme().back);
}

void Passage::eyes(App& app, float t, float left, float right, float shape, float lid, bool late) const {
    const Theme& theme = app.theme();
    const Seat seat{left, right};
    const Pose& pose = late ? now_ : old_;
    Pose home, column;
    home.home = true;
    home.glasses = old_.home ? old_.glasses : now_.glasses;
    column.glasses = pose.column && pose.glasses;
    if (old_.glasses && now_.glasses) {
        struct Rim { SDL_FPoint middle; float radius, width; };
        const auto rim = [&](int side) {
            const SDL_FPoint a = seat(side == 0 ? 262.0F : 602.0F, 292, HomeLeft, HomeRight), b = seat(ColumnX + (side == 0 ? 58 : 142) * Unit, ColumnY + 148 * Unit, ColumnLeft, ColumnRight);
            return Rim{{mix(a.x, b.x, shape), mix(a.y, b.y, shape)}, mix(84, 33 * Unit, shape), mix(18, 7 * Unit, shape)};
        };
        const Rim rims[2] = {rim(0), rim(1)};
        const SDL_Color amber = app.gfx.eyeOn(theme.back);
        const float from = rims[0].middle.x + rims[0].radius - 2, to = rims[1].middle.x - rims[1].radius + 2, high = rims[0].middle.y - 0.1F * rims[0].radius;
        std::vector<SDL_FPoint> bridge;
        for (const float edge : {-0.5F, 0.5F}) {
            for (int i = 0; i <= 12; ++i) {
                const float u = edge < 0 ? i / 12.0F : 1 - i / 12.0F;
                bridge.push_back({mix(from, to, u), high - 0.62F * u * (1 - u) * rims[0].radius + edge * rims[0].width});
            }
        }
        app.gfx.star(bridge, {(from + to) / 2, high - 0.155F * rims[0].radius}, amber);
        for (const Rim& one : rims) {
            app.gfx.star(disc(one.middle, one.radius + one.width / 2), one.middle, amber);
            app.gfx.star(disc(one.middle, one.radius - one.width / 2), one.middle, theme.cat);
        }
    }
    for (const int side : {0, 1}) {
        const auto place = [&](const Pose& cat) {
            const Eye eye = eyeOf(cat, side);
            const SDL_FPoint at = seat(eye.x, eye.y, cat.home ? HomeLeft : ColumnLeft, cat.home ? HomeRight : ColumnRight);
            return Eye{at.x, at.y, eye.radius};
        };
        const Eye a = place(home), b = place(column);
        const float x = mix(a.x, b.x, shape), y = mix(a.y, b.y, shape), r = mix(a.radius, b.radius, shape);
        const SDL_FPoint middle{x, y};
        if (lid < 0.97F) {
            if (pose.home || pose.column) {  // l'œil tel que la page le dessine
                const Eye eye = eyeOf(pose, side);
                app.gfx.scoop(late ? 1 : 0, {eye.x, eye.y}, middle, eye.radius + 3, r / eye.radius);
            } else {  // il passe, le regard vers la page qui sort
                const auto spot = [&](float dx, float dy, float radius, SDL_Color color) {
                    app.gfx.circle(static_cast<int>(std::lround(x + dx * r)), static_cast<int>(std::lround(y + dy * r)), static_cast<int>(std::lround(radius * r)), color);
                };
                spot(0, 0, 1, app.gfx.eyeOn(theme.back));
                spot(0.24F, 0.16F, 0.43F, darkColor(theme.cat) ? theme.cat : ink::Night);
                spot(0.38F, 0.01F, 0.11F, ink::Cream);
            }
        }
        if (lid <= 0) continue;
        const auto lens = [&](float radius, float shift, SDL_Color color) {  // ce que la paupière couvre
            std::vector<SDL_FPoint> points;
            const float reach = std::sqrt(std::max(0.0F, 1 - (shift / 2 / radius) * (shift / 2 / radius)));
            for (int i = 0; i <= 24; ++i) {
                const float u = reach * std::cos(3.1415927F * i / 24);
                points.push_back({middle.x + u * radius, middle.y - radius * std::sqrt(1 - u * u)});
            }
            for (int i = 1; i < 24; ++i) {
                const float u = -reach * std::cos(3.1415927F * i / 24);
                points.push_back({middle.x + u * radius, middle.y + radius * std::sqrt(1 - u * u) - shift});
            }
            app.gfx.star(points, {middle.x, middle.y - shift / 2}, color);
        };
        if (lid >= 0.97F) lens(r, 0, app.gfx.eyeOn(theme.back));  // fermé : un croissant, le même pour tous les regards
        lens(r + 3, mix(2 * (r + 3) - 0.5F, r * 0.24F, lid), theme.cat);
    }
}

void Passage::mouth(App& app, float t, float left, float right, float shape, bool late) const {
    const bool menu = old_.home || now_.home;
    const Pose& pose = late ? now_ : old_;
    const bool speaks = pose.home || pose.column;
    float open = 0;
    if (speaks && !late) open = 1 - smooth(seg(t, 0, menu ? 0.24F : 0.40F));
    if (speaks && late) open = settle(menu ? seg(t, 0.42F, 0.84F) : seg(t, 0.40F, 1));
    const float width = right - left, middle = (left + right) / 2, noseTip = mix(398, 368, shape);
    const float home = pose.home ? HomeLeft : ColumnLeft, homeRight = pose.home ? HomeRight : ColumnRight, scale = width / (homeRight - home);
    const float w = mix(width * 0.20F, std::min(pose.mouth.w * scale, width * 0.94F), open), h = mix(width * 0.075F, pose.mouth.h, open);
    const float y = mix(noseTip + width * 0.035F, pose.mouth.y, open);
    if (speaks && open > 0.12F) {
        constexpr float Rim = 5;  // la lèvre arrondie dépasse du rectangle
        const float kx = w / pose.mouth.w, ky = h / pose.mouth.h;
        app.gfx.scrap(late ? 1 : 0, {pose.mouth.x - Rim, pose.mouth.y - Rim, pose.mouth.w + 2 * Rim, pose.mouth.h + 2 * Rim},
                      {middle - w / 2 - Rim * kx, y - Rim * ky, w + 2 * Rim * kx, h + 2 * Rim * ky});
        return;
    }
    // Presque close : un petit sourire sous le nez.
    std::vector<SDL_FPoint> points;
    const SDL_FRect rect{middle - w / 2, y, w, h};
    for (int i = 0; i <= 20; ++i) points.push_back({rect.x + rect.w * i / 20, Gfx::lipsAt(rect, Jaw::Grin, 0.2F, i / 20.0F).first});
    for (int i = 19; i > 0; --i) points.push_back({rect.x + rect.w * i / 20, Gfx::lipsAt(rect, Jaw::Grin, 0.2F, i / 20.0F).second});
    app.gfx.star(points, {middle, y + h * 0.6F}, app.theme().jaw);
}

// Les lignes sous la bouche, descendues de off.
void Passage::words(App& app, bool late, float left, float right, float off) const {
    const SDL_FRect at{ColumnLeft + 14, 550, ColumnRight - ColumnLeft - 28, 170 - std::max(0.0F, off)};
    app.gfx.scrap(late ? 1 : 0, at, {(left + right) / 2 - at.w / 2, at.y + off, at.w, at.h});
}

void Passage::large(App& app, float t) {
    const bool leaving = old_.home;                       // du menu vers une page
    const Pose& other = leaving ? now_ : old_;
    const bool late = t > Swap;
    float left = 0, right = 0, shape = leaving ? 0.0F : 1.0F;
    if (other.column) {
        const float k = smooth(seg(t, 0.08F, 0.72F));
        shape = leaving ? k : 1 - k;
        left = mix(HomeLeft, ColumnLeft, shape);
        right = mix(HomeRight, ColumnRight, shape);
    } else {  // la page n'a pas de colonne : il s'en va à gauche, ou en revient
        shape = leaving ? smooth(seg(t, 0.14F, 0.52F)) : 1 - smooth(seg(t, 0.40F, 0.86F));
        const float away = 420 * (leaving ? smooth(seg(t, 0.30F, 0.92F)) : 1 - smooth(seg(t, 0, 0.52F)));
        left = mix(HomeLeft, ColumnLeft, shape) - away;
        right = mix(HomeRight, ColumnRight, shape) - away;
    }
    const float hide = ColumnRight - 24;
    const int edge = std::max(0, static_cast<int>(right) - 3);
    for (const bool out : {true, false}) {
        const bool plain = out ? !(old_.home || old_.column) : !(now_.home || now_.column);
        const Rows& list = out ? (plain ? oldAll_ : oldRows_) : (plain ? newAll_ : newRows_);
        const float late1 = list.size() > 1 ? 0.13F / (list.size() - 1) : 0;
        for (std::size_t i = 0; i < list.size(); ++i) {
            const float q = out ? start(seg(t, 0.03F + late1 * i, 0.36F + late1 * i)) : 1 - settle(seg(t, 0.32F + late1 * i, 0.84F + late1 * i));
            if (q >= 0.999F) continue;
            const SDL_Rect& row = list[i];
            const float x = row.x - q * (ScreenWidth - hide), cut = std::max(0.0F, edge - x);
            if (cut >= row.w) continue;
            app.gfx.scrap(out ? 0 : 1, {row.x + cut, static_cast<float>(row.y), row.w - cut, static_cast<float>(row.h)},
                          {x + cut, static_cast<float>(row.y), row.w - cut, static_cast<float>(row.h)});
        }
    }
    if (right <= 0) return;
    body(app, t, left, right, shape);
    eyes(app, t, left, right, shape, smooth(seg(t, 0.02F, 0.17F)) * (1 - smooth(seg(t, 0.50F, 0.66F))), late);
    mouth(app, t, left, right, shape, late);
    glasses(app, t, left);
    // Les lignes sous la bouche tombent, les nouvelles remontent.
    if (!other.column) return;
    const float off = leaving ? 200 * (1 - settle(seg(t, 0.52F, 0.92F))) : 200 * start(seg(t, 0, 0.26F));
    if (leaving ? t > 0.52F : t < 0.26F) words(app, leaving, left, right, off);
}

void Passage::light(App& app, float t) {
    const bool cat = old_.column && now_.column;
    const Rows& list = now_.column ? newRows_ : newAll_;
    const int from = cat ? 400 : 0;
    app.gfx.scrap(0, {0, 0, ScreenWidth, ScreenHeight}, {0, 0, ScreenWidth, ScreenHeight});
    if (old_.column) app.gfx.fill({0, 0, 400, ScreenHeight}, app.theme().back);
    // La nouvelle page descend rangée par rangée ; en revenant en arrière, elle remonte.
    const int done = static_cast<int>(std::lround(ScreenHeight * smooth(seg(t, 0.04F, 0.80F))));
    const int top = back_ ? ScreenHeight - done : 0, bottom = back_ ? ScreenHeight : done;
    app.gfx.fill({from, top, ScreenWidth - from, bottom - top}, app.theme().back);
    for (const SDL_Rect& row : list) {
        const int y0 = std::max(row.y, top), y1 = std::min(row.y + row.h, bottom);
        if (y1 <= y0) continue;
        const float place = static_cast<float>(back_ ? ScreenHeight - row.y - row.h : row.y) / ScreenHeight, go = 0.04F + 0.76F * (0.18F + 0.55F * place);
        // Un plateau, d'un seul tenant, ne glisse pas.
        const float slide = row.h > 600 ? 0 : 34 * (1 - settle(seg(t, go - 0.12F, go + 0.30F))) * (back_ ? 1 : -1);
        const float cut = std::max(0.0F, -slide - (row.x - from));
        app.gfx.scrap(1, {row.x + cut, static_cast<float>(y0), row.w - cut, static_cast<float>(y1 - y0)}, {row.x + cut + slide, static_cast<float>(y0), row.w - cut, static_cast<float>(y1 - y0)});
    }
    if (!cat && (old_.column || now_.column)) {
        // Un seul des deux écrans a le chat : il sort par la gauche, ou en revient.
        const bool comes = now_.column;
        const float away = 420 * (comes ? 1 - settle(seg(t, 0.20F, 1)) : start(seg(t, 0, 0.62F)));
        const float left = ColumnLeft - away, right = ColumnRight - away;
        if (right <= 0) return;
        body(app, t, left, right, 1);
        eyes(app, t, left, right, 1, comes ? 1 - smooth(seg(t, 0.45F, 0.80F)) : smooth(seg(t, 0, 0.30F)), comes);
        mouth(app, t, left, right, 1, comes);
        glasses(app, t, left);
        return words(app, comes, left, right, 0);
    }
    if (!cat) return;
    // Le chat ne bouge pas : il cligne, et son mot change sous le nez.
    const bool late = t > 0.40F;
    app.gfx.scrap(late ? 1 : 0, {0, 0, 400, ScreenHeight}, {0, 0, 400, ScreenHeight});
    const Pose& pose = late ? now_ : old_;
    app.gfx.fill({static_cast<int>(pose.mouth.x) - 4, static_cast<int>(pose.mouth.y) - 6, static_cast<int>(pose.mouth.w) + 8, static_cast<int>(pose.mouth.h) + 12}, app.theme().cat);
    eyes(app, t, ColumnLeft, ColumnRight, 1, smooth(seg(t, 0, 0.30F)) * (1 - smooth(seg(t, 0.55F, 0.90F))), late);
    mouth(app, t, ColumnLeft, ColumnRight, 1, late);
}
