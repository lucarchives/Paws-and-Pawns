#include "widgets.hpp"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <set>
#include <tuple>
#include <cmath>
#include <map>

int Focus::update(App& app, const Input& input) {
    if (input.direction()) {
        const int before = id;
        id = app.navigate(id, input.action);
        if (id != before) app.audio.play("cran");
    }
    if (input.pressed || input.tapped) {
        const int touched = app.hit(input.x, input.y);
        if (touched >= 0) {
            id = touched;
            if (input.tapped) {
                app.audio.play("valide");
                return id;
            }
        }
    }
    if (input.action != Action::Confirm) return -1;
    app.audio.play("valide");
    return id;
}

SDL_Rect ScrollList::item(int index) const {
    return {view.x, view.y + index * itemHeight - static_cast<int>(offset + lag), view.w, itemHeight - 8};
}

bool ScrollList::visible(int index) const {
    const SDL_Rect rect = item(index);
    return rect.y + rect.h > view.y && rect.y < view.y + view.h;
}

void ScrollList::ensureVisible(int count) {
    const float top = static_cast<float>(focus * itemHeight);
    offset = std::min(offset, top);
    offset = std::max(offset, top + itemHeight - 8 - view.h);
    offset = std::clamp(offset, 0.0F, std::max(0.0F, static_cast<float>(count * itemHeight - 8 - view.h)));
}

int ScrollList::update(App& app, const Input& input, int count, bool keys) {
    if (count == 0) return -1;
    focus = std::clamp(focus, 0, count - 1);
    const SDL_Point point{input.x, input.y - down};
    const bool inside = SDL_PointInRect(&point, &view);
    lag = lagFrom * (1 - Motion::ease((app.motion.now() - lagAt) / 120.0F));
    const float shown = offset + lag;
    if (keys && (input.action == Action::Up || input.action == Action::Down)) {
        const int before = focus;
        focus = std::clamp(focus + (input.action == Action::Up ? -1 : 1), 0, count - 1);
        if (focus != before) app.audio.play("cran");
        ensureVisible(count);
    }
    if (inside && (input.dragY != 0 || input.wheel != 0)) {
        offset -= input.dragY + input.wheel * itemHeight;
        offset = std::clamp(offset, 0.0F,
                            std::max(0.0F, static_cast<float>(count * itemHeight - 8 - view.h)));
    }
    if (offset + lag != shown) {  // le doigt tient la liste ; les touches et la molette la font glisser
        lagFrom = lag = app.motion.still || input.dragY != 0 ? 0 : shown - offset;
        lagAt = app.motion.now();
    }
    if (inside && input.tapped) {
        const int index = (input.y - down - view.y + static_cast<int>(offset + lag)) / itemHeight;
        if (index >= 0 && index < count) {
            focus = index;
            return index;
        }
    }
    return keys && input.action == Action::Confirm ? focus : -1;
}

void ScrollList::drawBar(App& app, int count, bool dark) const {
    down = app.lowered();
    if (tall()) return;  // au doigt, la ligne coupée suffit à dire que la liste continue
    const int total = count * itemHeight - 8;
    if (total <= view.h) return;
    const int height = std::max(30, view.h * view.h / total);
    const int y = view.y + static_cast<int>((view.h - height) * offset / (total - view.h));
    app.gfx.fill({view.x + view.w + 8, y, 6, height}, dark ? app.theme().soft : app.theme().onBack);
}

void MoveList::drawRibbon(App& app, const GameRecord& record) {
    const Theme& t = app.theme();
    const int first = record.at(0).sideToMove == chess::Color::Black ? 1 : 0, y = view.y + view.h / 2, count = static_cast<int>(record.size());
    if (count == 0) {
        app.gfx.middle("Les coups s'afficheront ici", view.x + 12, y, 19, t.soft, Align::Left, Plain, view.w - 24);
        return;
    }
    const Gfx::Clipped clipped(app.gfx, view);
    // Tout est mesuré d'abord : le coup affiché doit rester en vue.
    std::vector<std::pair<int, int>> spans;
    std::vector<int> starts;  // où commence chaque tour : la bande s'arrête là, pour ne rien couper à gauche
    int width = 12;
    for (int ply = 1; ply <= count; ++ply) {
        const int side = (ply - 1 + first) % 2;
        if (side == 0 || ply == 1) starts.push_back(width - 6), width += app.gfx.textWidth(std::to_string(record.at(0).fullmoveNumber + (ply - 1 + first) / 2), 19, Plain) + 16;
        const int left = badge && badge(static_cast<std::size_t>(ply - 1)) != nullptr ? 30 : 0, word = left + app.gfx.textWidth(app.san(record.sans()[ply - 1]), 21, Bold);
        spans.emplace_back(width, word);
        width += word + (side == 0 ? 18 : 28);
    }
    const auto turn = [&](float from) {
        const auto start = std::lower_bound(starts.begin(), starts.end(), static_cast<int>(from));
        return from <= 0 || start == starts.end() ? from : static_cast<float>(*start);
    };
    const float most = turn(static_cast<float>(std::max(0, width - view.w)));
    if (record.view() != lastView) {
        lastView = record.view();
        const int at = static_cast<int>(std::max<std::size_t>(1, lastView)) - 1;
        offset = std::clamp(offset, static_cast<float>(spans[at].first + spans[at].second + 40 - view.w), std::max(0.0F, spans[at].first - 60.0F));
        if (const float next = turn(offset); next < static_cast<float>(spans[at].first)) offset = next;
    }
    offset = std::clamp(offset, 0.0F, most);
    const int from = view.x - static_cast<int>(offset);
    for (int ply = 1; ply <= count; ++ply) {
        const auto [x, word] = spans[static_cast<std::size_t>(ply - 1)];
        const SDL_Rect cell{from + x - 9, y - 21, word + 18, 42};
        if (cell.x > view.x + view.w || cell.x + cell.w < view.x - 60) continue;
        const bool current = ply == static_cast<int>(record.view());
        const int side = (ply - 1 + first) % 2;
        if (side == 0 || ply == 1) app.gfx.middle(std::to_string(record.at(0).fullmoveNumber + (ply - 1 + first) / 2), from + x - 15, y, 19, t.soft, Align::Right, Plain);
        if (current) app.gfx.fill(cell, t.accent);
        const char* mark = badge ? badge(static_cast<std::size_t>(ply - 1)) : nullptr;
        if (mark != nullptr) medal(app, mark, {from + x, y - 12, 24, 24});
        app.gfx.middle(app.san(record.sans()[ply - 1]), from + x + (mark != nullptr ? 30 : 0), y, 21, current ? t.onAccent : t.onDeep, Align::Left, Bold);
        SDL_Rect touch{cell.x, view.y, cell.w, view.h};
        if (SDL_IntersectRect(&touch, &view, &touch)) shown.push_back({touch, static_cast<std::size_t>(ply)});
    }
}

std::optional<std::size_t> MoveList::update(App&, const Input& input, const GameRecord& record) {
    const SDL_Point point{input.x, input.y - down};
    if (!SDL_PointInRect(&point, &view)) return std::nullopt;
    if (ribbon) {
        offset = std::max(0.0F, offset - input.dragX - input.wheel * 60);
        if (input.tapped) for (const auto& [cell, ply] : shown) if (SDL_PointInRect(&point, &cell)) return ply;
        return std::nullopt;
    }
    offset = std::max(0.0F, offset - input.dragY - input.wheel * 34);
    if (!input.tapped) return std::nullopt;
    const int first = record.at(0).sideToMove == chess::Color::Black ? 1 : 0;
    const int row = (point.y - view.y - 10) / 34 + static_cast<int>(std::lround(offset / 34));
    const int column = input.x < view.x + 66 + (view.w - 76) / 2 ? 0 : 1;
    const int ply = row * 2 + column - first + 1;
    if (row < 0 || ply < 1 || ply > static_cast<int>(record.size())) return std::nullopt;
    return static_cast<std::size_t>(ply);
}

void MoveList::draw(App& app, const GameRecord& record) {
    const Theme& t = app.theme();
    down = app.lowered();
    ribbon = tall() && view.h < 112;
    shown.clear();
    if (tall() && view.h < 44) return;
    if (ribbon) return drawRibbon(app, record);
    const int first = record.at(0).sideToMove == chess::Color::Black ? 1 : 0;
    const int rows = (static_cast<int>(record.size()) + first + 1) / 2;
    // Toujours des lignes entières, même quand le doigt s'arrête entre deux.
    const int fit = std::max(1, (view.h - 10) / 34);
    if (record.view() != lastView) {
        lastView = record.view();
        const int row = (static_cast<int>(std::max<std::size_t>(1, lastView)) - 1 + first) / 2;
        offset = std::min(offset, static_cast<float>(row * 34));
        offset = std::max(offset, static_cast<float>((row + 1 - fit) * 34));
    }
    offset = std::clamp(offset, 0.0F, static_cast<float>(std::max(0, rows - fit) * 34));
    const int top = static_cast<int>(std::lround(offset / 34));
    if (record.size() == 0) {
        app.gfx.text("Les coups s'afficheront ici", view.x + 30, view.y + 14, 19, t.soft, Align::Left, Plain, view.w - 60);
        return;
    }
    const int half = (view.w - 76) / 2;
    for (int row = top; row < std::min(rows, top + fit); ++row) {
        const int y = view.y + 10 + (row - top) * 34;
        app.gfx.middle(std::to_string(record.at(0).fullmoveNumber + row), view.x + 54, y + 16, 18, t.soft, Align::Right, Plain);
        for (int column = 0; column < 2; ++column) {
            const int ply = row * 2 + column - first + 1;
            const SDL_Rect cell{view.x + 64 + column * half, y, half - 6, 32};
            if (ply < 1) {
                app.gfx.middle("...", cell.x + 12, y + 16, 19, t.soft, Align::Left, Plain);
                continue;
            }
            if (ply > static_cast<int>(record.size())) continue;
            const bool current = ply == static_cast<int>(record.view());
            const char* mark = badge ? badge(static_cast<std::size_t>(ply - 1)) : nullptr;
            const std::string san = app.san(record.sans()[ply - 1]);
            const int left = cell.x + (mark != nullptr ? 42 : 12);
            if (current) app.gfx.fill({cell.x, y, left - cell.x + app.gfx.textWidth(san, 19, Bold) + 14, 32}, t.accent);
            if (mark != nullptr) medal(app, mark, {cell.x + 10, y + 4, 24, 24});
            app.gfx.middle(san, left, y + 16, 19, current ? t.onAccent : t.onDeep, Align::Left, Bold);
        }
    }
}

// ---------- briques des écrans ----------

std::vector<std::string> split(const std::string& text) {
    std::vector<std::string> list;
    for (const char c : text) {
        if (list.empty() || (static_cast<unsigned char>(c) & 0xC0) != 0x80) list.emplace_back();
        list.back() += c;
    }
    return list;
}

std::size_t letters(const std::string& text) {
    std::size_t wide = 0, count = 0;
    for (const char c : text) {
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) ++count;
        if (static_cast<unsigned char>(c) >= 0xE3) ++wide;
    }
    return count + wide;
}

bool darkColor(SDL_Color color) { return color.r * 3 + color.g * 6 + color.b < 1250; }

SDL_Color inkOn(const App& app, SDL_Color ground) {
    const Theme& t = app.theme();
    const SDL_Color night = darkColor(t.onAccent) ? t.onAccent : ink::Night;
    return darkColor(ground) ? ink::Cream : night;
}

SDL_Color tile(App& app, const SDL_Rect& rect, SDL_Color color) {
    app.gfx.round(rect, 0, color);
    return inkOn(app, color);
}

SDL_Color pick(App& app, const SDL_Rect& rect, bool focused, SDL_Color base) {
    const SDL_Color amber = app.theme().accent;
    SDL_Rect part{};
    if (tall()) return tile(app, rect, base);  // au doigt, pas de curseur
    if (focused) {
        const SDL_Rect at = app.motion.follow(Motion::Amber, rect);
        if (SDL_RectEquals(&at, &rect)) return tile(app, rect, amber);
        app.gfx.round(rect, 0, base);
        if (SDL_IntersectRect(&at, &rect, &part)) app.gfx.fill(part, amber);
        return inkOn(app, amber);
    }
    const SDL_Color ink = tile(app, rect, base);
    if (app.motion.crossing(rect, part)) app.gfx.fill(part, amber);
    return ink;
}

SDL_Color choice(App& app, const SDL_Rect& rect, bool focused, bool alternate) {
    const Theme& t = app.theme();
    return pick(app, rect, focused, alternate ? t.other : t.card);
}

void title(App& app, const std::string& text, int x, int width) {
    if (tall()) {
        app.gfx.middle(text, 92, backTop() + 32, 50, app.theme().onBack, Align::Left, Title, width > 0 && width < 500 ? ScreenWidth - 92 - 230 : ScreenWidth - 108);
        return;
    }
    app.gfx.middle(text, x, 52, 72, app.theme().onBack, Align::Left, Title, width);
}

int label(App& app, const std::string& text, int x, int y, int width, int size, SDL_Color color, int face) {
    const int small = face == Title ? size * 7 / 10 : size * 7 / 8, step = face == Title ? small * 9 / 10 : small + small / 3;
    if (app.gfx.textWidth(text, small, face) <= width) return app.gfx.middle(text, x, y, size, color, Align::Left, face, width);
    app.gfx.paragraph(text, x, y - step, width, small, color, 2 * step, Align::Left, face);
    return width;
}

void note(App& app, const std::string& text, int x, int y, int width) {
    app.gfx.middle(text, x, y, 18, app.theme().onBack, Align::Left, Plain, width);
}

void key(App& app, const std::string& glyph, int x, int y, int radius, SDL_Color ground, SDL_Color ink) {
    if (Web && (glyph.empty() || glyph[0] < '0' || glyph[0] > '9')) return;  // pas de lettres de touches sans manette
    app.gfx.circle(x, y, radius, ground);
    app.gfx.glyph(glyph, static_cast<float>(x), static_cast<float>(y), radius * (glyph.size() > 1 && glyph[0] > 0 ? 9 : 11) / 10, ink, Bold);
}

void tabs(App& app, const std::vector<std::string>& names, int active, const SDL_Rect& area, int size, int firstZone, Align align) {
    const Theme& t = app.theme();
    if (tall()) {
        const int count = static_cast<int>(names.size()), y = Content.y;
        const auto fitting = [&](int perRow) {
            int fit = 36;
            for (const std::string& name : names) while (fit > 18 && app.gfx.textWidth(name, fit, Title) > Content.w / perRow - 20) --fit;
            return fit;
        };
        const int rows = count > 3 && fitting(count) < 27 ? 2 : 1, perRow = (count + rows - 1) / rows, fit = std::min(fitting(perRow), rows > 1 ? 32 : 36), high = rows > 1 ? 54 : 64;
        for (int i = 0; i < count; ++i) {
            const int line = i / perRow, inLine = std::min(perRow, count - line * perRow), k = i % perRow;
            const SDL_Rect rect{Content.x + Content.w * k / inLine, y + line * (high + 4), Content.w * (k + 1) / inLine - Content.w * k / inLine, high};
            const SDL_Color ink = tile(app, rect, i == active ? t.deep : t.card);
            app.gfx.middle(names[i], rect.x + rect.w / 2, rect.y + high / 2, fit, ink, Align::Center, Title, rect.w - 10);
            app.zone(rect, firstZone + i);
        }
        Content.y += rows * (high + 4) + 6, Content.h -= rows * (high + 4) + 6;
        return;
    }
    const int count = static_cast<int>(names.size()), pad = 16;
    const auto total = [&](int s) {
        int width = 4 * (count - 1);
        for (const std::string& name : names) width += app.gfx.textWidth(name, s, Title) + pad * 2;
        return width;
    };
    while (size > 16 && total(size) > area.w) --size;
    int x = align == Align::Right ? area.x + area.w - total(size) : area.x;
    std::vector<SDL_Rect> words;
    for (int i = 0; i < count; ++i) {
        const SDL_Rect rect{x, area.y, app.gfx.textWidth(names[i], size, Title) + pad * 2, area.h};
        if (i == active) app.gfx.round(app.motion.glide("onglet" + std::to_string(firstZone), rect), 0, t.deep);
        words.push_back(rect);
        app.zone(rect, firstZone + i);
        x += rect.w + 4;
    }
    for (int i = 0; i < count; ++i) {
        const SDL_Rect& rect = words[static_cast<std::size_t>(i)];
        app.gfx.middle(names[i], rect.x + pad, area.y + area.h / 2, size, i == active ? t.onDeep : t.onBack);
    }
}

std::string upper(const std::string& text) {
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = text[i], next = i + 1 < text.size() ? text[i + 1] : 0;
        if (c >= 'a' && c <= 'z') {
            result += static_cast<char>(c - 32);
        } else if (c == 0xC3 && next == 0x9F) {  // ß
            result += "SS";
            ++i;
        } else if (c == 0xC3 && next >= 0xA0 && next != 0xB7) {
            result += static_cast<char>(c);
            result += static_cast<char>(next - 32);
            ++i;
        } else if (c == 0xC5 && next == 0x93) {  // œ
            result += "\xC5\x92";
            ++i;
        } else if (c == 0xD0 && next >= 0xB0) {  // а à п
            result += static_cast<char>(0xD0);
            result += static_cast<char>(next - 32);
            ++i;
        } else if (c == 0xD1 && next >= 0x80 && next < 0x90) {  // р à я
            result += static_cast<char>(0xD0);
            result += static_cast<char>(next + 32);
            ++i;
        } else if (c == 0xD1 && next == 0x91) {  // ё
            result += "\xD0\x81";
            ++i;
        } else {
            result += static_cast<char>(c);
        }
    }
    return result;
}

Jaw jawOf(const std::string& name) { return name == "flat" ? Jaw::Flat : name == "moue" ? Jaw::Pout : Jaw::Grin; }

namespace {

float sideOf(const std::string& word) {
    const std::size_t count = letters(word);
    return count < 2 ? 0.34F : count < 3 ? 0.26F : count < 4 ? 0.19F : count < 6 ? 0.13F : 0.085F;
}

void speak(App& app, const Speech& speech, float x, float y, float scale, SDL_Color jaw, SDL_Color teeth, float open = 1) {
    const SDL_FRect rect{x + 14 * scale, y + speech.top * scale, 172 * scale, speech.height * scale};
    const Gfx::Squashed squashed(app.gfx, {x + 100 * scale, rect.y + rect.h * 0.35F}, 0.7F + 0.3F * open, 0.2F + 0.8F * open);
    app.gfx.mouth(rect, speech.jaw, jaw);
    app.gfx.teeth(speech.word, rect, speech.jaw, teeth, 0.12F, 0.07F, speech.side > 0 ? speech.side : sideOf(speech.word));
}

}  // namespace

void talkingCat(App& app, const std::string& cat, float x, float y, float scale, SDL_Color on, const Speech& speech, float open) {
    const Theme& t = app.theme();
    // Les flancs du chat, de 8 à 192 dans le dessin, tombent sur des pixels entiers.
    const float left = std::round((x + 8 * scale) / 2) * 2, width = std::round(184 * scale / 2) * 2;
    scale = width / 184;
    x = left - 8 * scale;
    if (cat.rfind("bot/", 0) != 0) {
        app.gfx.cat(cat, x, y, scale, on, app.eyesShut());
        const bool white = cat.find("blanc") != std::string::npos;
        speak(app, speech, x, y, scale, white ? ink::Red : t.jaw, white ? ink::Cream : t.teeth, open);
        return;
    }
    const std::string name = cat.substr(0, cat.find('@'));
    const Drawing* drawing = app.gfx.drawing(name);
    if (drawing == nullptr) return;
    app.gfx.draw(name, x, y, scale);
    Speech own = speech;
    const std::string& rest = drawing->rest;  // « grin ff5233 0.11 »
    const std::size_t space = rest.find(' ');
    own.jaw = jawOf(rest.substr(0, space));
    if (rest.size() > space + 8 && own.side < 0) own.side = std::strtof(rest.c_str() + space + 8, nullptr);
    if (own.side < 0) own.side = 0;
    speak(app, own, x, y, scale, rgb(static_cast<unsigned>(std::strtoul(rest.c_str() + space + 1, nullptr, 16))), ink::Cream, open);
    app.gfx.draw(name + "+", x, y, scale);
}

// À la verticale : le chat dans un bandeau, ses deux lignes à côté.
static void drawBand(App& app, const std::string& cat, const Speech& speech, const std::string& headline, const std::string& text) {
    const Theme& t = app.theme();
    const auto [wanted, under, unusedLeft, unusedLow] = band;
    const int foot = ScreenHeight - SafeBottom - 16;
    // La tête entière : ses oreilles à 18 du haut du dessin, le bas de sa mâchoire à 280.
    const int height = wanted == 0 ? 138 : std::clamp(foot - Content.y - 12 - wanted, 138, 330);
    const float scale = std::round(184 * (height - 4) / 262.0F / 2) * 2 / 184;
    const SDL_Rect rect{0, Content.y, ScreenWidth, height};
    static Motion::Turn<Speech> said;
    const float open = app.motion.turn(said, speech);
    {
        const Gfx::Clipped clipped(app.gfx, rect);
        const float x = 16 - 8 * scale, y = rect.y + 4 - 18 * scale;
        app.gfx.cat(cat, x, y, scale, t.back, app.eyesShut());
        const SDL_FRect mouth{x + 14 * scale, y + (said.shown.top - 6) * scale, 172 * scale, said.shown.height * scale};
        const Gfx::Squashed squashed(app.gfx, {x + 100 * scale, mouth.y + mouth.h * 0.35F}, 0.7F + 0.3F * open, 0.2F + 0.8F * open);
        app.gfx.mouth(mouth, said.shown.jaw, t.jaw);
        app.gfx.teeth(said.shown.word, mouth, said.shown.jaw, t.teeth, 0.12F, 0.07F, said.shown.side > 0 ? said.shown.side : sideOf(said.shown.word));
    }
    const bool large = height > 220;
    const int left = 16 + static_cast<int>(184 * scale) + (large ? 28 : 22), room = ScreenWidth - 16 - left;
    int size = large ? 50 : 38;
    while (size > 28 && app.gfx.textWidth(tr(headline), size, Title) > room) --size;
    const int lines = text.empty() ? 0 : app.gfx.paragraphHeight(text, room, large ? 21 : 19);
    int y = rect.y + std::max(0, (height - (size + 10 + lines + under)) / 2);
    app.gfx.middle(headline, left, y + size / 2, size, t.onBack, Align::Left, Title, room);
    y += size + 10;
    if (!text.empty()) app.gfx.paragraph(text, left, y, room, large ? 21 : 19, t.onBack, rect.y + height - under - y);
    band = {0, 0, left, y + lines};
    Content.y += height + 12, Content.h -= height + 12;
}

void column(App& app, const std::string& cat, const Speech& speech, const std::string& headline, const std::string& text) {
    if (tall()) return drawBand(app, cat, speech, headline, text);
    constexpr int Left = 26, Width = 348;
    constexpr float Scale = Width / 184.0F, x = Left - 8 * Scale, y = 4 * Scale;
    const Theme& t = app.theme();
    app.gfx.fill({Left, 540, Width, 180}, t.cat);
    static Motion::Turn<Speech> said;
    const float open = app.motion.turn(said, speech);
    app.pose.column = true;
    app.pose.glasses = cat == "chat/lun";
    app.pose.mouth = {x + 14 * Scale, y + said.shown.top * Scale, 172 * Scale, said.shown.height * Scale};
    app.gfx.cat(cat, x, y, Scale, t.back, app.eyesShut());
    {
        const Gfx::Squashed squashed(app.gfx, {x + 100 * Scale, app.pose.mouth.y + app.pose.mouth.h * 0.35F}, 0.7F + 0.3F * open, 0.2F + 0.8F * open);
        speak(app, said.shown, x, y, Scale, t.jaw, t.teeth);
    }
    const SDL_Color ink = inkOn(app, t.cat);
    const int middle = static_cast<int>(x + 100 * Scale);
    app.gfx.middle(headline, middle, 580, 44, ink, Align::Center, Title, 316);
    app.gfx.paragraph(text, middle - 158, 606, 316, 18, ink, 100, Align::Center);
}

namespace {
// Le chat de la robe ne se pose jamais sur sa propre couleur : celui d'OLED est du rouge des erreurs.
SDL_Color behind(const App& app, SDL_Color ground, const std::string& cat) {
    const SDL_Color fur = app.theme().cat;
    const bool own = cat.rfind("bot/", 0) != 0 && cat.find("blanc") == std::string::npos;
    return own && std::abs(ground.r - fur.r) + std::abs(ground.g - fur.g) + std::abs(ground.b - fur.b) < 60 ? app.theme().stage : ground;
}
}  // namespace

void stage(App& app, const SDL_Rect& rect, SDL_Color ground, const std::string& cat, const std::string& word, Jaw jaw) {
    ground = behind(app, ground, cat);
    app.gfx.round(rect, 0, ground);
    app.gfx.clip(&rect);
    const bool bot = cat.rfind("bot/", 0) == 0, tall = !bot && cat.rfind("court/", 0) != 0;
    // Tout en haut d'un téléphone, les oreilles restent sous l'heure.
    const int top = ::tall() && rect.y == 0 && app.lowered() == 0 ? SafeTop + 6 : 0;
    const float from = bot ? -4.0F : tall ? 4.0F : 71.0F, span = bot ? 281.0F : tall ? 284.0F : 193.0F, scale = (rect.h - top) / span;
    Speech speech{word, jaw, bot ? 204.0F : tall ? 204.0F : 196.0F, bot ? 66.0F : tall ? 72.0F : 62.0F, 0};
    // Sa bouche se ferme et se rouvre sur le mot suivant ; une pendule, elle, croque ses dix dernières secondes.
    static std::map<int, Motion::Turn<Speech>> said;
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    const bool clock = !word.empty() && digit(word.front()) && digit(word.back());
    float open = 1;
    if (!clock) {
        Motion::Turn<Speech>& turn = said[rect.y * 4096 + rect.x];
        open = app.motion.turn(turn, speech);
        speech = turn.shown;
    } else if (!app.motion.still && app.now() - app.bitAt < 300) {
        open = std::fabs(1 - 2 * std::min(1.0F, (app.now() - app.bitAt) / 240.0F));
    }
    const SDL_FPoint lean = app.gesture();
    const float x = rect.x + rect.w / 2.0F - 100 * scale + lean.x * scale;
    const Gfx::Squashed body(app.gfx, {x + 100 * scale, static_cast<float>(rect.y + rect.h)}, 1, 1 + lean.y);
    talkingCat(app, cat, x, rect.y + top - from * scale, scale, ground, speech, open);
    app.gfx.clip(nullptr);
}

void avatar(App& app, const std::string& bot, const SDL_Rect& rect, SDL_Color ground) {
    app.gfx.fill(rect, ground);
    const Gfx::Clipped clipped(app.gfx, rect);
    const float scale = rect.w / 232.0F;
    app.gfx.draw("bot/" + bot.substr(0, bot.find('@')), rect.x + 16 * scale, rect.y + (rect.h > rect.w * 9 / 10 ? 4 : -6) * scale, scale);
}

void plainCat(App& app, const std::string& cat, const SDL_Rect& rect, SDL_Color ground) {
    app.gfx.fill(rect, ground);
    const Gfx::Clipped clipped(app.gfx, rect);
    const float scale = rect.w / 232.0F;
    app.gfx.cat(cat, rect.x + 16 * scale, rect.y - 2 * scale, scale, ground);
}

void namedCat(App& app, const std::string& bot, const std::string& name, const SDL_Rect& rect, SDL_Color ground, float top) {
    app.gfx.fill(rect, ground);
    const Gfx::Clipped clipped(app.gfx, rect);
    const float scale = tall() ? std::min(rect.w / 252.0F, rect.h / 290.0F) : rect.w / 252.0F;
    Speech speech{upper(shortName(name)), Jaw::Grin, 204, 74, -1};
    if (tall()) return talkingCat(app, "bot/" + bot, rect.x + rect.w / 2.0F - 100 * scale, rect.y + rect.h - 282 * scale, scale, ground, speech);
    talkingCat(app, "bot/" + bot, rect.x + 26 * scale, rect.y - top * scale, scale, ground, speech);
}

void catTile(App& app, const SDL_Rect& rect, SDL_Color ground, const std::string& cat, const std::string& word, Jaw jaw, const std::string& extra) {
    ground = behind(app, ground, cat);
    app.gfx.fill(rect, ground);
    const Gfx::Clipped clipped(app.gfx, rect);
    const float view = rect.w / 264.0F, scale = view * 0.82F, x = rect.x + 50 * view, y = rect.y - 6 * view;
    talkingCat(app, cat, x, y, scale, ground, {word, jaw, 194, 62});
    if (!extra.empty()) app.gfx.draw(extra, x, y, scale);
}

std::string shortName(const std::string& name) {
    if (name == "Ding Liren") return "Liren";
    if (name == "GothamChess") return "Gotham";
    const std::size_t space = name.rfind(' ');
    return space == std::string::npos ? name : name.substr(space + 1);
}

int difficulty(App& app, int level, int right, int y, int height, SDL_Color ink, SDL_Color ground, bool word) {
    static const char* const names[] = {"Facile", "Moyen", "Difficile"};
    level = std::clamp(level, 1, 3);
    int width = height * 202 / 100;
    app.gfx.tinted("signe/dif" + std::to_string(level), {right - width, y - height / 2, width, height}, ink, ground);
    if (word) width += 14 + app.gfx.middle(names[level - 1], right - width - 14, y + height / 6, height * 3 / 4, ink, Align::Right);
    return width;
}

void eye(App& app, const SDL_Rect& rect, bool open, SDL_Color ink, SDL_Color ground) {
    // Il se ferme, ou se rouvre, au moment où l'on change le réglage.
    const float k = app.motion.glide("oeil" + std::to_string(rect.y * 4096 + rect.x), open ? 1.0F : 0.0F, 190), lid = k > 0.5F ? 2 * k - 1 : 1 - 2 * k;
    const Gfx::Squashed lids(app.gfx, {rect.x + rect.w / 2.0F, rect.y + rect.h * (k > 0.5F ? 0.5F : 0.65F)}, 1, std::max(0.12F, lid));
    app.gfx.tinted(k > 0.5F ? "signe/oui" : "signe/non", rect, ink, ground);
}

void result(App& app, const SDL_Rect& rect, int outcome) {
    const SDL_FRect box{rect.x + 3.0F, rect.y + 3.0F, rect.w - 6.0F, rect.h - 6.0F};
    app.gfx.mouth(box, outcome > 0 ? Jaw::Grin : outcome < 0 ? Jaw::Pout : Jaw::Flat, outcome > 0 ? Good : outcome < 0 ? ink::Red : rgb(0x8f7cc4));
}

SDL_Color gradeCat(App& app, int grade, const SDL_Rect& rect, SDL_Color beside) {
    constexpr SDL_Color Violet = rgb(0x6b4bb8);
    static constexpr SDL_Color grounds[GradeCount] = {ink::Lilac, ink::Night, Violet, ink::Lilac, Violet, ink::Amber, ink::Lilac, Violet};
    const auto close = [](SDL_Color a, SDL_Color b) { return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b) < 90; };
    SDL_Color ground = grounds[std::clamp(grade, 1, GradeCount) - 1];
    // Le chat mauve ne se voit pas sur le lilas, ni la panthère sur la nuit : le violet va à tous.
    for (const SDL_Color other : {Violet, ink::Pink}) if (close(ground, beside) || close(ground, app.theme().back)) ground = other;
    app.gfx.fill(rect, ground);
    app.gfx.draw("grade/" + std::to_string(grade), static_cast<float>(rect.x), static_cast<float>(rect.y + rect.h - rect.w), rect.w / 1000.0F);
    return ground;
}

void padlock(App& app, const SDL_Rect& rect, SDL_Color color, SDL_Color ground) { app.gfx.tinted("signe/cadenas", rect, color, ground); }

void medal(App& app, const std::string& name, const SDL_Rect& rect) {
    struct Mark { const char* name; unsigned color; const char* text; };
    static constexpr Mark marks[] = {{"brillant", 0x12a594, "!!"}, {"tres-bon", 0x3f7cf0, "!"}, {"imprecision", 0xe8a30c, "?!"}, {"erreur", 0xee7a1a, "?"}, {"gaffe", 0xc5203a, "??"}, {"force", 0x8f7cc4, "="}};
    for (const Mark& mark : marks) {
        if (name != mark.name) continue;
        app.gfx.circle(rect.x + rect.w / 2, rect.y + rect.h / 2, rect.w / 2, rgb(mark.color));
        app.gfx.glyph(mark.text, rect.x + rect.w / 2.0F, rect.y + rect.h / 2.0F, rect.w * 4 / 5, {255, 255, 255, 255}, Title);
        return;
    }
    app.gfx.sign("medaille/" + name, rect);
}

void fang(App& app, const SDL_Rect& rect, SDL_Color color, int radius, bool upward) {
    app.gfx.round(rect, radius, color);
    app.gfx.fill({rect.x, rect.y + (upward ? rect.h - radius : 0), rect.w, radius}, color);
}

void progress(App& app, const SDL_Rect& rect, int done, int count, SDL_Color on, SDL_Color off) {
    const int gap = count > 30 ? 2 : 4;
    const float at = app.motion.glide("etapes", static_cast<float>(done), 260);
    for (int i = 0; i < count; ++i) {
        const int x0 = rect.x + (rect.w + gap) * i / count, x1 = rect.x + (rect.w + gap) * (i + 1) / count - gap;
        app.gfx.fill({x0, rect.y, x1 - x0, rect.h}, off);
        const float part = std::clamp(at - i, 0.0F, 1.0F);
        if (part > 0) app.gfx.fill({x0, rect.y, static_cast<int>(std::lround((x1 - x0) * part)), rect.h}, on);
    }
}

void gauge(App& app, const SDL_Rect& rect, float part, SDL_Color on, SDL_Color off) {
    app.gfx.fill(rect, off);
    const int width = static_cast<int>(std::lround(rect.w * std::clamp(part, 0.0F, 1.0F) * app.motion.arrival(420)));
    if (width > 0) app.gfx.fill({rect.x, rect.y, width, rect.h}, on);
}

SDL_Color panel(App& app, int y) { return tile(app, {SidePanel.x, y, SidePanel.w, KeysTop - y}, app.theme().deep); }

void goButton(App& app, int y, const std::string& label, int zone, const char* glyph) {
    const Theme& t = app.theme();
    const SDL_Rect rect{PanelLeft, y, PanelWidth, 62};
    const SDL_Color ink = tile(app, rect, t.accent);
    app.gfx.middle(label, rect.x + 22, rect.y + 31, 40, ink, Align::Left, Title, rect.w - 96);
    key(app, glyph, rect.x + rect.w - 40, rect.y + 31, 19, t.deep, t.onDeep);
    app.zone(rect, zone);
}

void strip(App& app, int y, const std::string& line1, const std::string& line2, SDL_Color ground) {
    const SDL_Rect rect{PanelLeft, y, PanelWidth, 76};
    const SDL_Color ink = tile(app, rect, ground);
    app.gfx.middle(line1, rect.x + 18, rect.y + 27, 32, ink, Align::Left, Title, rect.w - 36);
    app.gfx.middle(line2, rect.x + 18, rect.y + 57, 18, ink, Align::Left, Plain, rect.w - 36);
}

void waiting(App& app, const std::string& headline, double part) {
    if (app.top() != nullptr) app.top()->quiet = true;  // l'échiquier vient juste après
    const Theme& t = app.theme();
    const float Bend = 0.16F, Margin = tall() ? 30 : 70, Step = ((tall() ? ScreenWidth - 32 : 1200) - 2 * Margin) / 10;
    const SDL_Color ink = tile(app, {0, 0, ScreenWidth, ScreenHeight}, t.deep);
    const int top = tall() ? ScreenHeight / 2 - 320 : 0;
    const SDL_FRect mouth = tall() ? SDL_FRect{16, top + 290.0F, ScreenWidth - 32.0F, 190} : SDL_FRect{40, 246, 1200, 330};
    app.gfx.middle(headline, ScreenWidth / 2, top + 70, tall() ? 52 : 72, ink, Align::Center, Title, ScreenWidth - (tall() ? 40 : 100));
    app.gfx.tinted("regard/parcours", tall() ? SDL_Rect{ScreenWidth / 2 - 163, top + 150, 326, 102} : SDL_Rect{436, 132, 408, 128}, t.deep, ink::Cream);
    app.gfx.mouth(mouth, Jaw::Grin, t.jaw, Bend);
    // Dix dents, que le crème remplit de gauche à droite sans s'arrêter.
    const auto row = [&](SDL_Color color) {
        for (int i = 0; i < 10; ++i) {
            const float left = Margin + i * Step + 3;
            app.gfx.tooth(mouth, Jaw::Grin, Bend, left / mouth.w, (left + Step - 6) / mouth.w, tall() ? 8 : 13, color);
        }
    };
    row(mix(t.jaw, ink::Night, 0.25F));
    {
        const Gfx::Clipped clipped(app.gfx, {static_cast<int>(mouth.x), 0, static_cast<int>(std::lround(Margin + 10 * Step * part)), ScreenHeight});
        row(ink::Cream);
    }
    app.gfx.middle(percent(static_cast<int>(part * 100)), ScreenWidth / 2, top + (tall() ? 540 : 622), 60, t.accent, Align::Center);
    if (tall()) backButton(app, "Arrêter", true);
    else hints(app, {40, 675, 1200, 28}, {{Action::Back, "Arrêter"}}, ink);
}

void lastSeconds(App& app, long left, int& second) {
    const int now = left > 0 && left < 10000 ? static_cast<int>(left / 1000) : -1;
    if (now >= 0 && now != second) app.audio.play("croque"), app.bitAt = app.now();
    second = now;
}

void minusTag(App& app, const SDL_Rect& rect, const std::string& label, int level, SDL_Color ground) {
    const SDL_Color ink = tile(app, rect, ground);
    const int middle = rect.y + rect.h / 2;
    const int left = Web ? 16 : 48;
    key(app, "−", rect.x + 26, middle, 14, ink, ground);
    int right = rect.x + rect.w - 16;
    if (level > 0) right -= difficulty(app, level, right, middle, std::min(32, rect.h - 14), ink, ground) + 10;
    app.gfx.middle(label, (rect.x + left + right) / 2, middle, 18, ink, Align::Center, Bold, right - rect.x - left);
    app.actionZone(rect, Action::Minus);
}

// ---------- tri ----------

int levelOf(const char* name) { return name[0] == 'F' ? 1 : name[0] == 'M' ? 2 : 3; }

std::vector<int> SortPanel::order(const App& app, std::vector<int> items, const std::function<int(int)>& level) {
    items.erase(std::remove_if(items.begin(), items.end(), [&](int i) { return !app.settings.shownLevels[level(i) - 1]; }), items.end());
    const int sorting = app.settings.sorting;
    if (sorting > 0) std::stable_sort(items.begin(), items.end(), [&](int a, int b) { return sorting == 1 ? level(a) < level(b) : level(a) > level(b); });
    return items;
}

namespace {

constexpr const char* Sorts[3] = {"Ordre du cours", "Facile d'abord", "Difficile d'abord"};
constexpr int SortZone = 9000;

// Trois chats qui grandissent, ou qui rapetissent.
int growing(App& app, int right, int middle, int height, bool down, SDL_Color ink, SDL_Color ground) {
    app.gfx.mirror(down);
    const int width = difficulty(app, 3, right, middle, height, ink, ground);
    app.gfx.mirror(false);
    return width;
}

}  // namespace

void SortPanel::tag(App& app, const SDL_Rect& rect, SDL_Color ground) {
    const SDL_Color ink = tile(app, rect, ground);
    const int middle = rect.y + rect.h / 2, sorting = app.settings.sorting;
    const int left = Web ? 16 : 48;
    key(app, "−", rect.x + 26, middle, 14, ink, ground);
    int right = rect.x + rect.w - 16;
    if (sorting > 0) right -= growing(app, right, middle, std::min(30, rect.h - 14), sorting == 2, ink, ground) + 10;
    const bool narrow = app.gfx.textWidth(Sorts[sorting], 18, Bold) > right - rect.x - left;
    app.gfx.middle(narrow ? "Trier" : Sorts[sorting], (rect.x + left + right) / 2, middle, 18, ink, Align::Center, Bold, right - rect.x - left);
    app.actionZone(rect, Action::Minus);
}

bool SortPanel::update(App& app, const Input& input) {
    if (!open) {
        if (input.action != Action::Minus) return false;
        open = true;
        focus = app.settings.sorting;
        return true;
    }
    int chosen = -1;
    if (input.tapped) {
        const int id = app.hit(input.x, input.y);
        if (id >= SortZone && id < SortZone + 6) chosen = focus = id - SortZone;
        else if (id != SortZone + 9) open = false;
    }
    if (input.action == Action::Up || input.action == Action::Down) {
        focus = (focus + (input.action == Action::Up ? 5 : 1)) % 6;
        app.audio.play("cran");
    }
    if (input.action == Action::Confirm) chosen = focus;
    if (input.action == Action::Back || input.action == Action::Minus) open = false;
    if (chosen < 0) return true;
    Settings& s = app.settings;
    if (chosen < 3) {
        s.sorting = chosen;
        open = false;
        app.audio.play("valide");
    } else {
        s.shownLevels[chosen - 3] = !s.shownLevels[chosen - 3];
        app.toggled(s.shownLevels[chosen - 3]);
        // Tout cacher n'aurait pas de sens.
        if (std::none_of(s.shownLevels.begin(), s.shownLevels.end(), [](bool on) { return on; })) s.shownLevels.fill(true);
    }
    s.save();
    return true;
}

void SortPanel::draw(App& app) {
    if (!open) return;
    const Theme& t = app.theme();
    app.gfx.fill({0, 0, ScreenWidth, ScreenHeight}, withAlpha(t.deep, 205));
    app.zone({0, 0, ScreenWidth, ScreenHeight}, SortZone + 8);
    const SDL_Rect box{ScreenWidth / 2 - 240, tall() ? 0 : 44, 480, 632};
    if (tall()) app.lower((ScreenHeight - 632) / 2);
    const SDL_Color ink = tile(app, box, t.card);
    app.zone(box, SortZone + 9);
    app.gfx.middle("Trier", box.x + 32, box.y + 48, 66, ink);
    const SDL_Color row = mix(t.card, ink, 0.1F);
    for (int i = 0; i < 6; ++i) {
        const SDL_Rect rect{box.x + 32, box.y + (i < 3 ? 102 + i * 72 : 360 + (i - 3) * 62), 416, i < 3 ? 64 : 54};
        const bool on = i < 3 && app.settings.sorting == i;
        const SDL_Color ground = on ? t.accent : row, word = tile(app, rect, ground);
        const int middle = rect.y + rect.h / 2;
        if (i < 3) {
            const int taken = i == 0 ? 0 : growing(app, rect.x + rect.w - 18, middle, 34, i == 2, word, ground);
            app.gfx.middle(Sorts[i], rect.x + 18, middle, 36, word, Align::Left, Title, rect.w - 48 - taken);
        } else {
            static const char* const names[3] = {"Facile", "Moyen", "Difficile"};
            const int width = app.gfx.middle(names[i - 3], rect.x + 18, middle, 28, word, Align::Left, Title, 180);
            difficulty(app, i - 2, rect.x + 18 + width + 70, middle, 28, word, ground);
            eye(app, {rect.x + rect.w - 76, middle - 18, 58, 36}, app.settings.shownLevels[i - 3], word, ground);
        }
        if (focus == i) frame(app, rect);
        app.zone(rect, SortZone + i);
    }
    app.gfx.middle("Afficher", box.x + 32, box.y + 339, 18, ink, Align::Left, Plain, 416);
    hints(app, {box.x + 32, box.y + 576, 420, 28}, bare({{Action::Confirm, "Choisir"}, {Action::Back, "Fermer"}}), ink);
}

void header(App& app, const std::string& name, const std::string& subtitle) {
    const Theme& t = app.theme();
    const int width = app.gfx.middle(name, 26, 52, 72, t.onBack, Align::Left, Title, 620);
    app.gfx.middle(subtitle, 26 + width + 26, 62, 19, t.onBack, Align::Left, Plain, 1228 - width - 26);
}

void sideButton(App& app, const SDL_Rect& rect, int side, bool on, bool focused) {
    static const char* names[3] = {"Blancs", "Noirs", "Hasard"};
    const Theme& t = app.theme();
    const SDL_Color ink = tile(app, rect, on ? t.accent : t.card);
    int size = std::min(36, rect.h * 9 / 20);
    for (const char* name : names) while (size > 17 && app.gfx.textWidth(name, size, Title) > rect.w - 14) --size;
    app.gfx.middle(names[side], rect.x + rect.w / 2, rect.y + rect.h / 2, size, ink, Align::Center);
    if (focused) frame(app, rect);
}

void frame(App& app, const SDL_Rect& rect) {
    if (tall()) return;
    const SDL_Rect at = app.motion.follow(Motion::Frame, rect);
    if (SDL_RectEquals(&at, &rect)) outline(app, rect);
    else app.moving = {{at.x, at.y + app.lowered(), at.w, at.h}, {app.gfx.clipped().x, app.gfx.clipped().y + app.lowered(), app.gfx.clipped().w, app.gfx.clipped().h}};  // en chemin, il passe au-dessus de tout
}

void outline(App& app, const SDL_Rect& rect) {
    const Theme& t = app.theme();
    for (const auto& [inset, width, color] : {std::tuple{0, 5, t.onBack}, {5, 3, darkColor(t.onBack) ? t.accent : t.deep}}) {
        const SDL_Rect r{rect.x + inset, rect.y + inset, rect.w - 2 * inset, rect.h - 2 * inset};
        app.gfx.fill({r.x, r.y, r.w, width}, color);
        app.gfx.fill({r.x, r.y + r.h - width, r.w, width}, color);
        app.gfx.fill({r.x, r.y + width, width, r.h - 2 * width}, color);
        app.gfx.fill({r.x + r.w - width, r.y + width, width, r.h - 2 * width}, color);
    }
}

void button(App& app, const SDL_Rect& rect, const std::string& label, bool focused, bool primary) {
    const Theme& t = app.theme();
    const SDL_Color ink = pick(app, rect, focused, primary ? t.deep : t.card);
    app.gfx.middle(label, rect.x + rect.w / 2, rect.y + rect.h / 2, std::min(40, rect.h * 11 / 20), ink, Align::Center, Title, rect.w - 24);
}

const char* glyphOf(Action action) {
    switch (action) {
        case Action::Confirm: return "A";
        case Action::Back: return "B";
        case Action::X: return "X";
        case Action::Y: return "Y";
        case Action::L: return "L";
        case Action::R: return "R";
        case Action::ZL: return "ZL";
        case Action::ZR: return "ZR";
        case Action::Plus: return "+";
        case Action::Minus: return "−";
        default: return "?";
    }
}

namespace {

// Sans R à côté de lui, L vaut pour les deux gâchettes : « L R ».
int glyphWidth(const Hint& hint, bool both) { return both && hint.first == Action::L ? 46 : 28; }

int hintWidth(App& app, const Hint& hint, int size, bool both) {
    return glyphWidth(hint, both) + (hint.second.empty() ? 6 : 8 + app.gfx.textWidth(hint.second, size) + 20);
}

void drawHint(App& app, const Hint& hint, int x, int y, int size, SDL_Color ink, bool both) {
    const SDL_Color word = darkColor(ink) ? ink::Cream : ink::Night;
    const int glyph = glyphWidth(hint, both);
    // Zone élargie : plus facile à toucher sur l'écran de la console.
    const SDL_Rect zone{x - 6, y - 24, hintWidth(app, hint, size, both) - (hint.second.empty() ? 0 : 6), 48};
    if (glyph > 28) {
        app.gfx.circle(x + 14, y, 14, ink);
        app.gfx.circle(x + glyph - 14, y, 14, ink);
        app.gfx.fill({x + 14, y - 14, glyph - 28, 28}, ink);
        app.gfx.glyph("L", x + 15.0F, static_cast<float>(y), 15, word, Bold);
        app.gfx.glyph("R", x + glyph - 15.0F, static_cast<float>(y), 15, word, Bold);
        app.actionZone({zone.x, zone.y, 6 + glyph / 2, zone.h}, Action::L);
        app.actionZone({x + glyph / 2, zone.y, zone.w - 6 - glyph / 2, zone.h}, Action::R);
    } else {
        key(app, glyphOf(hint.first), x + 14, y, 14, ink, word);
        app.actionZone(zone, hint.first);
    }
    app.gfx.middle(hint.second, x + glyph + 8, y, size, ink, Align::Left, Plain);
}

// Place les rappels ligne par ligne ; renvoie le nombre de lignes.
int laid(App& app, const SDL_Rect& area, const std::vector<Hint>& items, int size, SDL_Color ink, bool draw) {
    const bool both = std::none_of(items.begin(), items.end(), [](const Hint& hint) { return hint.first == Action::R; });
    int x = area.x, row = 0;
    for (const Hint& hint : items) {
        const int width = hintWidth(app, hint, size, both);
        if (x + width - 20 > area.x + area.w && x > area.x) {
            x = area.x;
            ++row;
        }
        if (draw) drawHint(app, hint, x, area.y + 14 + row * 40, size, ink, both);
        x += width;
    }
    return row + 1;
}

}  // namespace

// Les langues bavardes prennent des lettres plus petites plutôt qu'une ligne de trop.
// Sans manette : des boutons, un dessin et un mot.
static void labels(App& app, const SDL_Rect& area, const std::vector<Hint>& items, SDL_Color ink) {
    if (items.empty()) return;
    const Theme& t = app.theme();
    const SDL_Color ground = darkColor(ink) || SDL_memcmp(&ink, &t.onBack, 3) == 0 ? t.deep : t.raised;
    const int count = static_cast<int>(items.size()), height = tall() ? 62 : 46, y = area.y + 14 - height / 2;
    const auto drawn = [](const std::string& name) { return name == "Retour" || name == "Quitter" || name == "Fermer" || name == "Arrêter" || name == "Menu" || name == "Revanche" || name == "Bilan complet" || name == "Voir le plateau" || name.rfind("Annuler", 0) == 0; };
    int size = 20;
    const auto widthOf = [&](const Hint& hint) { return app.gfx.textWidth(hint.second, size, Bold) + 36 + (drawn(hint.second) ? 30 : 0); };
    const auto total = [&] { int width = 8 * (count - 1); for (const Hint& hint : items) width += widthOf(hint); return width; };
    while (size > 13 && total() > area.w) --size;
    const int spare = tall() ? std::max(0, area.w - total()) / count : 0;  // sur un téléphone, ils prennent toute la largeur
    int x = area.x;
    for (const Hint& hint : items) {
        const SDL_Rect rect{x, y, widthOf(hint) + spare, height};
        const SDL_Color word = tile(app, rect, hint.second == "Quitter" ? t.action : ground);
        const int left = drawn(hint.second) ? 30 : 0;
        const int from = rect.x + (rect.w - left - app.gfx.textWidth(hint.second, size, Bold)) / 2;
        if (left > 0) icon(app, hint.second, from + 9.0F, y + height / 2.0F, 12, word);
        app.gfx.middle(hint.second, from + left, y + height / 2, size, word, Align::Left, Bold, rect.w - 20 - left);
        app.actionZone(rect, hint.first);
        x += rect.w + 8;
    }
}

void hints(App& app, const SDL_Rect& area, const std::vector<Hint>& items, SDL_Color ink) {
    if (Web) return labels(app, area, items, ink);
    int size = 18;
    while (size > 12 && laid(app, area, items, size, ink, false) > std::max(1, (area.h + 12) / 40)) --size;
    laid(app, area, items, size, ink, true);
}

void footer(App& app, const std::vector<Hint>& items, int x, int width) {
    if (tall()) {
        std::vector<Hint> kept = bare(items);
        const auto back = std::find_if(kept.begin(), kept.end(), [](const Hint& hint) { return hint.first == Action::Back; });
        if (back != kept.end()) backButton(app, back->second == "Retour" ? std::string{} : back->second), kept.erase(back);
        return hints(app, {16, ScreenHeight - SafeBottom - 58, ScreenWidth - 32, 28}, kept, app.theme().onBack);
    }
    noticeSpot = {x, 658, width > 0 ? width : ScreenWidth - 26 - x, 54};
    hints(app, {x, 675, noticeSpot.w, 28}, bare(items), app.theme().onBack);
}

void keys(App& app, const std::vector<Hint>& items, bool first) {
    const Theme& t = app.theme();
    // « Reculer » et « Avancer » gardent leur place, à gauche : au doigt, on appuie plusieurs fois de suite au même endroit.
    // Au dernier coup, « Avancer » reste là, éteint : rien d'autre ne vient se glisser sous le doigt.
    std::vector<Hint> kept = items;
    const std::string main = first && !items.empty() ? items.front().second : std::string{};
    const auto named = [&](const char* name) { return std::find_if(kept.begin(), kept.end(), [&](const Hint& hint) { return hint.second == name; }); };
    int steps = 0;
    if (const auto back = named("Reculer"); back != kept.end()) {
        steps = 2;
        std::rotate(kept.begin(), back, back + 1);
        if (const auto on = named("Avancer"); on != kept.end()) std::rotate(kept.begin() + 1, on, on + 1);
        else kept.insert(kept.begin() + 1, {Action::None, "Avancer"});
    }
    // Les deux pas ont toujours la même largeur, les autres boutons se partagent le reste.
    const auto spot = [&](int i) {
        const int count = static_cast<int>(kept.size());
        if (steps == 0) return SidePanel.x + SidePanel.w * i / count;
        const int step = SidePanel.w / std::max(count, tall() ? 5 : 7);
        return i <= steps ? SidePanel.x + step * i : SidePanel.x + step * steps + (SidePanel.w - step * steps) * (i - steps) / (count - steps);
    };
    noticeSpot = {SidePanel.x, place.keys, SidePanel.w, ScreenHeight - place.keys};
    if (Web) {
        // Un dessin, un mot. À la verticale, la sortie est en haut à gauche, avec son nom.
        app.lower(0);
        if (tall()) {
            auto out = std::find_if(kept.begin(), kept.end(), [](const Hint& hint) { return hint.second == "Quitter"; });
            if (out == kept.end()) out = std::find_if(kept.begin(), kept.end(), [](const Hint& hint) { return hint.first == Action::Back; });
            if (out != kept.end()) backButton(app, out->second, false, out->first), kept.erase(out);
        }
        const int count = static_cast<int>(kept.size()), top = place.keys, height = ScreenHeight - SafeBottom - top;
        if (tall()) app.gfx.fill({0, top, ScreenWidth, ScreenHeight - top}, count == 0 ? t.deep : t.raised);  // sans bouton, pas de barre vide
        for (int i = 0; i < count; ++i) {
            const auto& [action, label] = kept[static_cast<std::size_t>(i)];
            const int x0 = spot(i), x1 = i + 1 == count ? SidePanel.x + SidePanel.w : spot(i + 1);
            const SDL_Rect rect{x0, top, x1 - x0, ScreenHeight - top};
            const SDL_Color ground = label == main ? t.accent : label == "Quitter" ? t.action : i % 2 == 0 ? t.raised : t.raisedToo;
            SDL_Color ink = tile(app, rect, ground);
            if (action == Action::None) ink = mix(ground, ink, 0.35F);  // éteint, mais d'une couleur pleine : les traits d'un dessin se recouvrent
            const float x = rect.x + rect.w / 2.0F, y = top + height / 2.0F;
            const bool drawn = icon(app, label, x, y - 15, 14, ink);
            app.gfx.middle(label, rect.x + rect.w / 2, static_cast<int>(y) + (drawn ? 21 : 0), drawn ? 18 : 21, ink, Align::Center, Bold, rect.w - 8);
            if (action != Action::None) app.actionZone(rect, action);
        }
        return;
    }
    const int count = static_cast<int>(kept.size());
    for (int i = 0; i < count; ++i) {
        const auto& [action, label] = kept[static_cast<std::size_t>(i)];
        const int x0 = spot(i), x1 = i + 1 == count ? SidePanel.x + SidePanel.w : spot(i + 1);
        const SDL_Rect rect{x0, KeysTop, x1 - x0, ScreenHeight - KeysTop};
        const SDL_Color ground = action == Action::Back || label == "Quitter" ? t.action : label == main ? t.accent : i % 2 == 0 ? t.raised : t.raisedToo;
        SDL_Color ink = tile(app, rect, ground);
        if (action == Action::None) ink = mix(ground, ink, 0.35F);
        app.gfx.glyph(glyphOf(action == Action::None ? Action::R : action), rect.x + rect.w / 2.0F, rect.y + 30.0F, 32, ink, Title);
        app.gfx.middle(label, rect.x + rect.w / 2, rect.y + 60, 18, ink, Align::Center, Plain, rect.w - 10);
        if (action != Action::None) app.actionZone(rect, action);
    }
}

void corner(App& app, int x, int y, const std::string& large, const std::string& small, SDL_Color ink, Align align, int width) {
    app.gfx.middle(large, x, y, 42, ink, align, Title, width);
    app.gfx.middle(small, x, y + 32, 17, ink, align, Plain, width);
}

void playerStage(App& app, const SDL_Rect& rect, const PlayerInfo& player, SDL_Color ground, const std::string& word) {
    const std::string white = player.color == chess::Color::White ? "blanc-" : "";
    const std::string cat = player.bot.empty() ? "court/" + white + (player.active ? "vus" : "dor") : "bot/" + player.bot;
    stage(app, rect, ground, cat, word, player.active ? Jaw::Grin : Jaw::Flat);
    // Une scène basse : la flèche de retour prend la gauche, le nom passe à droite.
    const bool shallow = tall() && rect.y == 0 && rect.h - SafeTop < 160;
    corner(app, shallow ? rect.x + rect.w - 20 : rect.x + 20, tall() ? rect.y + rect.h - 58 : rect.y + 36, player.name, player.detail, inkOn(app, ground), shallow ? Align::Right : Align::Left, 138);
}

void clockTag(App& app, const SDL_Rect& rect, const PlayerInfo& player) {
    const Theme& t = app.theme();
    const SDL_Color ink = tile(app, rect, player.hurry ? ink::Red : player.active ? t.card : t.raised);
    app.gfx.middle(player.clock, rect.x + rect.w / 2, rect.y + rect.h / 2, 34, ink, Align::Center, Title, rect.w - 10);
}

void captures(App& app, int x, int y, int width, chess::Color side, const chess::Position& position) {
    static const int initial[7] = {0, 8, 2, 2, 2, 1, 1};
    static const int value[7] = {0, 1, 3, 3, 5, 9, 0};
    int count[2][7]{};
    int balance = 0;
    for (const chess::Piece& piece : position.squares) {
        const int type = static_cast<int>(piece.type);
        ++count[static_cast<int>(piece.color)][type];
        balance += piece.color == side ? value[type] : -value[type];
    }
    const chess::Color enemy = side == chess::Color::White ? chess::Color::Black : chess::Color::White;
    int total = 0;
    for (int type = 1; type <= 5; ++type) total += std::max(0, initial[type] - count[static_cast<int>(enemy)][type]);
    if (total == 0 && balance <= 0) return;
    const std::string lead = balance > 0 ? "+" + std::to_string(balance) : "";
    const int room = width - 16 - (lead.empty() ? 0 : 34);
    const int step = total <= 1 ? 26 : std::min(22, (room - 26) / (total - 1)), pieces = total == 0 ? 0 : 26 + step * (total - 1);
    app.gfx.fill({x, y, pieces + 12 + (lead.empty() ? 0 : 34), 30}, app.theme().dark);
    int at = x + 6;
    for (int type = 5; type >= 1; --type) {
        for (int i = initial[type] - count[static_cast<int>(enemy)][type]; i > 0; --i, at += step) {
            app.gfx.piece({static_cast<chess::PieceType>(type), enemy}, {at, y + 2, 26, 26});
        }
    }
    app.gfx.middle(lead, x + pieces + 10, y + 15, 17, inkOn(app, app.theme().dark), Align::Left, Bold);
}

SDL_Color groundOf(const App& app, const std::string& bot) {
    // Pas de fond ambre derrière un pelage roux ou un accessoire doré.
    static const std::set<std::string> golden = {"malo", "gaspard", "ines", "mina", "elena", "raphael", "magnar", "caissa",
                                                 "fischer", "polgar", "kasparov", "carlsen", "caruana", "gotham", "harmon", "spassky"};
    return golden.count(bot.substr(0, bot.find('@'))) > 0 ? app.theme().stage : app.theme().accent;
}

void verdict(App& app, const SDL_Rect& rect, Quality quality) {
    struct Look { const char* cat; const char* word; Jaw jaw; };
    static constexpr Look looks[QualityCount] = {
        {"court/fier", "Brillant !", Jaw::Grin}, {"court/joi", "Très bon !", Jaw::Grin}, {"court/joi", "Parfait !", Jaw::Grin},
        {"court/vus", "Excellent", Jaw::Grin}, {"court/vus", "Bien", Jaw::Grin}, {"court/lun", "Théorie", Jaw::Flat},
        {"court/cote", "Imprécis", Jaw::Flat}, {"court/dou", "Erreur", Jaw::Pout}, {"court/las", "Manqué", Jaw::Pout},
        {"court/eff", "Gaffe !", Jaw::Pout}, {"court/las", "Forcé", Jaw::Flat},
    };
    const Look& look = looks[static_cast<int>(quality)];
    const QualityInfo& info = qualityInfo(quality);
    stage(app, rect, {info.r, info.g, info.b, 255}, look.cat, upper(tr(look.word)), look.jaw);
}

void poster(App& app, const Poster& p, const std::vector<Hint>& items) {
    constexpr float Scale = 1280 / 384.6F;
    const Theme& t = app.theme();
    if (tall()) {
        // Le chat en grand, la fin de l'histoire, puis les boutons empilés.
        app.gfx.fill({0, 0, ScreenWidth, ScreenHeight}, p.ground);
        const int count = static_cast<int>(items.size()), buttons = ScreenHeight - SafeBottom - 20 - 84 - 8 - ((count - 1 + 1) / 2) * 74 + 8, won = p.news.empty() ? 0 : 84;
        const float scale = std::min(2.1F, (buttons - won - 194 - SafeTop) / 296.0F);
        const int text = buttons - won - 190;
        {
            const SDL_Rect scene{0, 0, ScreenWidth, text};
            const Gfx::Clipped clipped(app.gfx, scene);
            talkingCat(app, p.cat, ScreenWidth / 2.0F - 100 * scale, text - 290 * scale, scale, p.ground, {p.word, p.jaw, 204, 72, letters(p.word) < 8 ? 0.15F : 0.07F});
        }
        app.gfx.fill({0, text, ScreenWidth, ScreenHeight - text}, t.deep);
        app.gfx.middle(p.left, 24, text + 44, 48, t.accent, Align::Left, Title, ScreenWidth - 170);
        app.gfx.middle(p.right, ScreenWidth - 24, text + 46, 30, t.onDeep, Align::Right, Title, 130);
        app.gfx.paragraph(p.leftText, 24, text + 74, ScreenWidth - 48, 21, t.onDeep, 58);
        app.gfx.middle(p.rightText, 24, text + 152, 18, t.soft, Align::Left, Plain, ScreenWidth - 48);
        const int several = static_cast<int>(p.news.size()), share = several == 0 ? 0 : (ScreenWidth - 32 - 6 * (several - 1)) / several;
        for (int i = 0; i < several; ++i) drawNews(app, p.news[static_cast<std::size_t>(i)], {16 + i * (share + 6), buttons - 84, share, 76});
        for (int i = 0; i < count; ++i) {
            const auto& [action, name] = items[static_cast<std::size_t>(i)];
            const bool whole = i == 0;
            const int row = i == 0 ? 0 : 1 + (i - 1) / 2;
            const int inRow = i == 0 ? 1 : std::min(2, count - 1 - (row - 1) * 2), place = i == 0 ? 0 : (i - 1) % 2;
            const int width = (ScreenWidth - 32 - 8 * (inRow - 1)) / inRow;
            const SDL_Rect rect{16 + place * (width + 8), buttons + (row == 0 ? 0 : 92 + (row - 1) * 74), width, whole ? 84 : 66};
            const SDL_Color word = tile(app, rect, whole ? t.accent : t.raised);
            app.gfx.middle(name, rect.x + rect.w / 2, rect.y + rect.h / 2, whole ? 46 : 30, word, Align::Center, Title, rect.w - 24);
            app.actionZone(rect, action);
        }
        return;
    }
    app.gfx.round({0, 0, ScreenWidth, ScreenHeight}, 0, p.ground);
    talkingCat(app, p.cat, 92.3F * Scale, -84 * Scale, Scale, p.ground, {p.word, p.jaw, 204, 72, letters(p.word) < 8 ? 0.15F : 0.07F});
    const SDL_Color ink = inkOn(app, p.ground);
    app.gfx.middle(p.left, 34, 526, 54, ink, Align::Left, Title, 286);
    app.gfx.paragraph(p.leftText, 34, 556, 286, 19, ink, 92);
    app.gfx.middle(p.right, 1246, 466, 54, ink, Align::Right, Title, 268);
    app.gfx.paragraph(p.rightText, 978, 496, 268, 19, ink, 150, Align::Right);
    for (std::size_t i = 0; i < p.news.size(); ++i) drawNews(app, p.news[i], {984, 34 + static_cast<int>(i) * 88, 262, 80});
    app.gfx.fill({0, 660, ScreenWidth, 60}, t.deep);
    noticeSpot = {34, 662, 1212, 54};
    hints(app, {34, 676, 1220, 28}, items, t.onDeep);
}

void evalBar(App& app, int y, double& shown, double target) {
    shown += (target - shown) * 0.18;
    const int white = static_cast<int>(std::lround(SidePanel.w * shown / 100));
    app.gfx.fill({SidePanel.x, y, SidePanel.w, 14}, rgb(0x6f5ba6));
    app.gfx.fill({SidePanel.x, y, white, 14}, ink::Cream);
    app.gfx.fill({SidePanel.x + SidePanel.w / 2 - 1, y, 3, 14}, ink::Red);
}

const Opening* openingOf(const App& app, const GameRecord& record) {
    if (record.keyAt(0) != chess::positionKey(chess::initialPosition())) return nullptr;
    for (std::size_t ply = std::min<std::size_t>(record.view(), 40); ply > 0; --ply) {
        if (const Opening* opening = app.openings.find(record.at(ply))) return opening;
    }
    return nullptr;
}

std::string openingLabel(const App& app, const GameRecord& record) {
    const Opening* opening = openingOf(app, record);
    return opening == nullptr ? std::string{} : opening->eco + "  " + openingName(opening->name);
}

std::string endText(const chess::GameStatus& status) {
    switch (status.reason) {
        case chess::EndReason::Checkmate:
            return status.result == chess::Result::WhiteWins
                ? "Échec et mat, les Blancs gagnent" : "Échec et mat, les Noirs gagnent";
        case chess::EndReason::Stalemate: return "Pat, partie nulle";
        case chess::EndReason::Material: return "Nulle, matériel insuffisant";
        case chess::EndReason::FiftyMoves: return "Nulle, règle des 50 coups";
        case chess::EndReason::Repetition: return "Nulle, triple répétition";
        case chess::EndReason::Time:
            if (status.result == chess::Result::Draw) return "Nulle au temps, matériel insuffisant";
            return status.result == chess::Result::WhiteWins
                ? "Temps écoulé, les Blancs gagnent" : "Temps écoulé, les Noirs gagnent";
        case chess::EndReason::Resignation:
            return status.result == chess::Result::WhiteWins
                ? "Abandon, les Blancs gagnent" : "Abandon, les Noirs gagnent";
        case chess::EndReason::None: break;
    }
    return {};
}

bool browse(GameRecord& record, Action action) {
    switch (action) {
        case Action::L: record.previous(); return true;
        case Action::R: record.next(); return true;
        case Action::ZL: record.goTo(0); return true;
        case Action::ZR: record.goTo(record.size()); return true;
        default: return false;
    }
}

std::string levelText(int rating) {
    if (rating < 800) return "Débutant";
    if (rating < 1200) return "Amateur";
    if (rating < 1600) return "Joueur de club";
    if (rating < 2000) return "Confirmé";
    if (rating < 2400) return "Expert";
    return "Maître";
}
