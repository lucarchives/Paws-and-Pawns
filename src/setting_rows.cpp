#include "setting_rows.hpp"

#include <algorithm>
#include <cmath>

namespace setting {

namespace {

int* volumeOf(Settings& settings, int id) { return id == Effects ? &settings.effects : id == Music ? &settings.music : nullptr; }

void save(App& app) {
    if (!app.settings.save()) app.toast("Enregistrement des réglages impossible");
}

// On entend tout de suite le résultat : un coup joué, ou la valse elle-même.
void setVolume(App& app, int& volume, int wanted) {
    Settings& s = app.settings;
    volume = std::clamp(wanted, 0, VolumeSteps);
    app.audio.setVolumes(s.effects, s.music);
    app.audio.stop("valide");
    if (&volume == &s.effects) app.audio.play("pose");
    save(app);
}

void tallVolume(App& app, const SDL_Rect& rect, int id, const char* label, int volume) {
    const Theme& t = app.theme();
    const SDL_Color ink = tile(app, rect, t.card);
    const int base = id == Effects ? Notch : 2 * Notch, top = rect.y + 44, height = rect.h - 54;
    app.gfx.middle(label, rect.x + 18, rect.y + 25, 33, ink, Align::Left, Title, 330);
    app.gfx.middle(volume == 0 ? tr("Coupé") : say("{0} sur {1}", {std::to_string(volume), std::to_string(VolumeSteps)}), rect.x + rect.w - 18, rect.y + 25, 20, ink, Align::Right, Bold, 160);
    for (int k = 0; k < 2; ++k) {
        const SDL_Rect key{k == 0 ? rect.x + 14 : rect.x + rect.w - 14 - 62, top, 62, height};
        app.gfx.fill(key, t.deep);
        const int x = key.x + 31, y = key.y + height / 2;
        app.gfx.fill({x - 10, y - 2, 20, 5}, t.onDeep);
        if (k == 1) app.gfx.fill({x - 2, y - 10, 5, 20}, t.onDeep);
        app.zone({key.x - 6, rect.y + 38, 74, rect.h - 38}, base + (k == 0 ? std::max(1, volume - 1) : std::min(static_cast<int>(VolumeSteps), volume + 1)));
    }
    const int left = rect.x + 86, width = rect.w - 172;
    for (int i = 0; i < VolumeSteps; ++i) {
        const int x0 = left + width * i / VolumeSteps, x1 = left + width * (i + 1) / VolumeSteps;
        app.gfx.fill({x0, top, x1 - x0 - 4, height}, i < volume ? t.action : mix(t.card, t.action, 0.22F));
        app.zone({x0, rect.y + 38, x1 - x0, rect.h - 38}, base + i + 1);
    }
}

// Une jauge et son chiffre, de 0 à 10.
void volumeLine(App& app, const SDL_Rect& rect, int id, bool on, const char* label, const char* detail, int volume) {
    const Theme& t = app.theme();
    if (tall()) return tallVolume(app, rect, id, label, volume);
    const SDL_Color ink = choice(app, rect, on);
    constexpr int Width = 26, Digits = 60;
    const int right = rect.x + rect.w - 26, left = right - Digits - VolumeSteps * Width, middle = rect.y + rect.h / 2;
    const SDL_Color full = on ? ink : t.action;
    app.zone(rect, id);
    const SDL_Rect bar{left, middle - 11, VolumeSteps * Width, 22};
    const int filled = static_cast<int>(std::lround(app.motion.glide(id == Effects ? "volume/effets" : "volume/musique", static_cast<float>(volume * Width))));
    app.gfx.fill(bar, mix(ink, on ? t.accent : t.card, 0.75F));
    if (filled > 0) app.gfx.fill({bar.x, bar.y, filled, bar.h}, full);
    for (int i = 0; i < VolumeSteps; ++i) app.zone({left + i * Width, rect.y, Width, rect.h}, (id == Effects ? Notch : 2 * Notch) + i + 1);
    app.gfx.middle(std::to_string(volume), right, middle, 38, full, Align::Right, Title);
    int room = left - 20 - rect.x - 26;
    if (volume == 0) room -= 20 + app.gfx.middle("Coupé", left - 18, middle, 18, ink, Align::Right, Plain);
    app.gfx.middle(label, rect.x + 26, rect.y + 20, 32, ink, Align::Left, Title, room);
    app.gfx.middle(detail, rect.x + 26, rect.y + 43, 17, ink, Align::Left, Plain, room);
}

}  // namespace

// Une valeur écrite, ou l'œil ouvert ou fermé.
void line(App& app, const SDL_Rect& rect, int id, bool focused, const std::string& label, const std::string& detail, const std::string& value, bool on) {
    const Theme& t = app.theme();
    const SDL_Color ink = choice(app, rect, focused && !tall());
    const int right = rect.x + rect.w - (tall() ? 16 : 26), middle = rect.y + rect.h / 2, up = (rect.h - Height) / 2, left = rect.x + (tall() ? 18 : 26);
    int room = rect.w - 52;
    if (value.empty()) {
        eye(app, {right - 78, middle - 24, 78, 48}, on, ink, focused && !tall() ? t.accent : t.card);
        room -= 78 + 14 + 16 + app.gfx.middle(on ? "Oui" : "Non", right - 78 - 14, middle, 18, ink, Align::Right, Plain);
    } else {
        if (tall()) chevron(app, right - 4, middle, 9, ink);
        room -= 24 + app.gfx.middle(value, right - (tall() ? 22 : 0), middle, tall() ? 30 : 38, focused || tall() ? ink : t.action, Align::Right, Title, tall() ? 200 : 330);
    }
    app.gfx.middle(label, left, rect.y + up + 20, 32, ink, Align::Left, Title, room);
    app.gfx.middle(detail, left, rect.y + up + 44, 17, ink, Align::Left, Plain, room);
    app.zone(rect, id);
}

void draw(App& app, Row row, const SDL_Rect& rect, const Focus& focus) {
    const Settings& s = app.settings;
    const bool on = focus.id == row;
    switch (row) {
        case Effects: return volumeLine(app, rect, row, on, "Effets sonores", "Les pièces, les menus et la voix des chats", s.effects);
        case Music: return volumeLine(app, rect, row, on, "Musique", "La valse des menus", s.music);
        case Animations: return line(app, rect, row, on, "Animations", "Le chat change de page, les menus glissent", {}, s.animations);
        case Coordinates: return line(app, rect, row, on, "Coordonnées", "Lettres et chiffres dans les cases", {}, s.coordinates);
        case LegalMoves: return line(app, rect, row, on, "Coups possibles", "Un signe sur les cases où la pièce peut aller", {}, s.legalMoves);
        case Tongue:  // toujours lisible sans connaître la langue affichée
            return line(app, rect, row, on, std::string(language().code) == "en" ? "Language" : tr("Langue") + " / Language",
                        s.language.empty() ? "Suit la langue de la console" : "Choisie dans l'application", language().name);
        case Letters: {
            // Certaines langues n'ont pas d'initiales à elles : la notation internationale y est la seule.
            const bool local = s.localNotation && language().pieces[0] != 0;
            std::string letters;
            for (const char* piece : {"K", "Q", "R", "B", "N"}) letters += (letters.empty() ? "" : ", ") + (local ? localSan(piece) : piece);
            return line(app, rect, row, on, "Notation des coups", say("Exemple : {0}", {local ? localSan("Nf3") + ", " + localSan("Qxd5+") : "Nf3, Qxd5+"}), letters);
        }
    }
}

int update(App& app, Focus& focus, const Input& input) {
    Settings& s = app.settings;
    if (int* volume = volumeOf(s, focus.id); volume != nullptr && (input.action == Action::Left || input.action == Action::Right)) {
        setVolume(app, *volume, *volume + (input.action == Action::Left ? -1 : 1));
        return -1;
    }
    if (Web && input.held && !input.pressed && !input.tapped) {  // un doigt qui glisse sur la jauge
        const int under = app.hit(input.x, input.y);
        for (const int base : {static_cast<int>(Notch), 2 * Notch}) {
            int& volume = base == Notch ? s.effects : s.music;
            if (input.dragX != 0 && under > base && under <= base + VolumeSteps && volume != under - base) setVolume(app, volume, under - base);
        }
    }
    const int chosen = focus.update(app, input);
    const auto notch = [](int id) { return (id > Notch && id <= Notch + VolumeSteps) || (id > 2 * Notch && id <= 2 * Notch + VolumeSteps); };
    if (notch(focus.id)) focus.id = focus.id / Notch == 1 ? Effects : Music;  // un doigt sur une jauge
    if (notch(chosen)) {
        int& volume = *volumeOf(s, focus.id);
        // Toucher le premier cran une seconde fois coupe le son.
        const int wanted = chosen % Notch;
        setVolume(app, volume, wanted == 1 && volume == 1 ? 0 : wanted);
        return -1;
    }
    const auto toggle = [&](bool& value) {
        value = !value;
        app.toggled(value);
    };
    switch (chosen) {
        case Effects:
        case Music: {
            int& volume = *volumeOf(s, chosen);
            setVolume(app, volume, (volume + 1) % (VolumeSteps + 1));
            return -1;
        }
        case Letters: toggle(s.localNotation); break;
        case Coordinates: toggle(s.coordinates); break;
        case LegalMoves: toggle(s.legalMoves); break;
        case Animations:
            toggle(s.animations);
            app.motion.still = !s.animations;
            break;
        case Tongue: app.push(makeLanguageScreen(app)); return -1;
        default: return chosen;
    }
    save(app);
    return -1;
}

void mark(App& app, const SDL_Rect& rect, int id, bool focused, bool active) {
    const Theme& t = app.theme();
    if (focused) {
        frame(app, {rect.x - 4, rect.y - 4, rect.w + 8, rect.h + 8});
    } else if (active) {
        for (const SDL_Rect& side : {SDL_Rect{rect.x - 4, rect.y - 4, rect.w + 8, 6}, {rect.x - 4, rect.y + rect.h - 2, rect.w + 8, 6},
                                     {rect.x - 4, rect.y - 4, 6, rect.h + 8}, {rect.x + rect.w - 2, rect.y - 4, 6, rect.h + 8}}) app.gfx.fill(side, t.accent);
    }
    if (active) medal(app, "bon", {rect.x + rect.w - 18, rect.y - 8, 26, 26});
    app.zone(rect, id);
}

void coat(App& app, const Theme& coat, const SDL_Rect& rect, int id, bool focused) {
    const Theme* current = &app.theme();
    app.gfx.fill(rect, coat.back);
    app.gfx.clip(&rect);
    app.gfx.setCoat(coat);
    app.gfx.cat("chat/vus", rect.x + 7.0F, rect.y + 3.0F, 71 / 200.0F, coat.back);
    app.gfx.setCoat(*current);
    app.gfx.clip(nullptr);
    app.gfx.middle(coat.name, rect.x + 42, rect.y + 103, 15, app.theme().onBack, Align::Center, Plain, 87);
    mark(app, rect, id, focused, app.settings.theme == coat.key);
}

void wear(App& app, const Theme& coat) {
    app.settings.theme = coat.key;
    app.applyTheme();
    app.audio.stop("valide");
    app.audio.play("robe", 1, 1, 160);  // une fois arrêté sur une robe
    app.applySkin();
    save(app);
}

}  // namespace setting
