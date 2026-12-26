#include "app.hpp"
#include "screens.hpp"
#include "strong_engine.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cmath>
#include <climits>

#ifdef PAWS_SWITCH
#include <switch.h>
#endif

bool App::initialize(const AppPaths& paths, bool hidden, bool network, std::string& error) {
    settings.load(paths.data);
    saved.load(paths.data);
    history.load(paths.data);
    revisions.load(paths.data);
    assets_ = paths.assets;
    if (!gfx.initialize(paths.assets, hidden, error)) return false;
    applyLanguage();
    applyTheme();
    reader_.initialize();
    std::string warning;
    if (!openings.load(paths.assets + "/data/openings.tsv", warning)) toast(warning);
    if (!puzzles.load(paths.assets + "/data/puzzles.txt", warning)) toast(warning);
    skins = std::make_unique<TexturePackManager>(paths.skins, paths.data + "/skin_actif.bin");
    std::string skinError, skinWarning;
    if (!skins->initialize(skinError, skinWarning)) toast(skinError);
    else if (!skinWarning.empty()) toast(skinWarning);
    if (!audio.initialize(paths.assets, warning)) toast("Son indisponible");
    audio.setVolumes(settings.effects, settings.music);
    applySkin();
    lichess = std::make_unique<lichess::LichessClient>(paths.data + "/lichess_token.txt");
    if (network) {
        if (!http.initialize() || !lichess->initialize(warning)) toast("Réseau indisponible");
    }
    updater.initialize(paths.program, network);
    screens_.push_back(makeHomeScreen());
    transitionAt_ = openedAt_ = SDL_GetTicks();
    audio.play("signature");
    return true;
}

void App::shutdown() {
    screens_.clear();
    dialog_.reset();
    http.shutdown();
    updater.shutdown();
    if (lichess) lichess->shutdown();
    strong::shutdown();
    audio.shutdown();
    reader_.shutdown();
    gfx.shutdown();
}

void App::applyLanguage() {
    setLanguage(settings.language, assets_);
    gfx.languageChanged();
}

void App::applyTheme() {
    for (const Theme& theme : themes()) {
        if (settings.theme == theme.key) gfx.setTheme(theme);
    }
}

void App::applySkin() {
    std::string error, warning;
    const BoardStyle* board = &boardStyles().front();
    for (const BoardStyle& style : boardStyles()) if (settings.board == style.key) board = &style;
    std::string pieces = pieceSets().front().key;
    for (const PieceSet& set : pieceSets()) if (settings.pieces == set.key) pieces = set.key;
    if (!gfx.applySkin(*skins, *board, pieces, error)) toast(error);
    if (audio.available()) audio.applyTexturePack(*skins, warning);
    if (!warning.empty()) toast(warning);
}

void App::run() {
    while (running_) {
        const Uint32 start = SDL_GetTicks();
        if (!frame(reader_.poll())) break;
        const Uint32 elapsed = SDL_GetTicks() - start;
        if (elapsed < 8) SDL_Delay(8 - elapsed);
    }
    if (restart || !leaving_) return;
    // Il salue pendant que l'écran s'éteint.
    constexpr Uint32 Closing = 800;
    audio.skipWaiting();
    audio.music(false);
    audio.play("aurevoir");
    audio.fadeOut(Closing);
    const Uint32 start = SDL_GetTicks();
    for (Uint32 age = 0; age < Closing; age = SDL_GetTicks() - start) {
        gfx.begin();
        if (Screen* screen = top()) screen->draw(*this);
        gfx.fill({0, 0, ScreenWidth, ScreenHeight}, withAlpha(ink::Night, static_cast<Uint8>(std::min(255U, age * 320 / Closing))));
        gfx.present();
        SDL_Delay(8);
    }
}

void App::toggled(bool on) {
    audio.stop("valide");
    audio.play(on ? "marche" : "arret");
}

bool App::frame(const Input& raw) {
    now_ = SDL_GetTicks();
    if (raw.quit) running_ = false;
    http.update();
    updater.update();
    if (lichess) {
        lichess->update();
        online.process(*this);
    }
    if (dialog_) {
        updateDialog(raw);
    } else if (Screen* screen = top()) {
        Input input = raw;
        if (input.tapped) {
            const int id = hit(input.x, input.y);
            if (id != INT_MIN && id < 0) {
                input.action = static_cast<Action>(-id);
                input.player = 0;
                input.tapped = false;
            }
        }
        screen->update(*this, input);
    }
    applyPending();
    if (reader_.paired() && std::none_of(screens_.begin(), screens_.end(), [](const auto& screen) { return screen->twoPads(); })) reader_.unpair();
    if (screens_.empty()) running_ = false;
    if (!running_) return false;

    gfx.begin();
    zones_.clear();
    top()->draw(*this);
    // La valse suit les quatre notes de l'ouverture.
    audio.music(!top()->quiet && now_ - openedAt_ > 1150);
    if (dialog_) {
        zones_.clear();
        drawDialog();
    }
    if (static_cast<Sint32>(toastUntil_ - now_) > 0) {
        const float left = (toastUntil_ - now_) / 250.0F;
        const Uint8 alpha = static_cast<Uint8>(255 * std::min(1.0F, left));
        const int width = std::min(1100, gfx.textWidth(toast_, 20, Bold) + 56);
        const SDL_Rect box{(ScreenWidth - width) / 2, 24, width, 54};
        gfx.fill({box.x - 4, box.y - 4, box.w + 8, box.h + 8}, withAlpha(theme().deep, alpha));
        gfx.round(box, 0, withAlpha(theme().accent, alpha));
        gfx.middle(toast_, ScreenWidth / 2, box.y + 27, 20, withAlpha(theme().onAccent, alpha), Align::Center, Bold, width - 40);
    }
    const Uint32 age = now_ - transitionAt_;
    if (age < 180) {
        gfx.fill({0, 0, ScreenWidth, ScreenHeight},
                 withAlpha(theme().back, static_cast<Uint8>(255 - age * 255 / 180)));
    }
    gfx.present();
    return true;
}

void App::push(std::unique_ptr<Screen> screen) {
    audio.play("valide");
    auto shared = std::make_shared<std::unique_ptr<Screen>>(std::move(screen));
    pending_.push_back([this, shared] { screens_.push_back(std::move(*shared)); });
}

void App::pop() {
    audio.stop("valide");
    audio.play("retour");
    pending_.push_back([this] {
        if (!screens_.empty()) screens_.pop_back();
        if (Screen* screen = top()) screen->resumed(*this);
    });
}

void App::replace(std::unique_ptr<Screen> screen) {
    audio.play("valide");
    auto shared = std::make_shared<std::unique_ptr<Screen>>(std::move(screen));
    pending_.push_back([this, shared] {
        if (!screens_.empty()) screens_.pop_back();
        screens_.push_back(std::move(*shared));
    });
}

void App::applyPending() {
    if (pending_.empty()) return;
    std::vector<std::function<void()>> operations;
    operations.swap(pending_);
    audio.skipWaiting();
    for (const auto& operation : operations) operation();
    zones_.clear();
    transitionAt_ = now_;
    // Un message de l'écran précédent ne doit pas masquer le nouveau.
    if (toastAt_ < now_) toastUntil_ = now_;
}

std::optional<SDL_Point> App::middleOf(int id) const {
    for (auto zone = zones_.rbegin(); zone != zones_.rend(); ++zone) {
        if (zone->id == id) return SDL_Point{zone->rect.x + zone->rect.w / 2, zone->rect.y + zone->rect.h / 2};
    }
    return std::nullopt;
}

int App::hit(int x, int y) const {
    const SDL_Point point{x, y};
    for (auto zone = zones_.rbegin(); zone != zones_.rend(); ++zone) {
        if (SDL_PointInRect(&point, &zone->rect)) return zone->id;
    }
    return INT_MIN;
}

int App::navigate(int focus, Action direction) const {
    const Zone* from = nullptr;
    for (const Zone& zone : zones_) {
        if (zone.id == focus) from = &zone;
    }
    if (from == nullptr) {
        for (const Zone& zone : zones_) {
            if (zone.id >= 0) return zone.id;
        }
        return focus;
    }
    const bool horizontal = direction == Action::Left || direction == Action::Right;
    const int sign = direction == Action::Left || direction == Action::Up ? -1 : 1;
    int best = focus;
    long bestCost = LONG_MAX;
    for (const Zone& zone : zones_) {
        if (zone.id < 0 || zone.id == focus) continue;
        const SDL_Rect& a = from->rect;
        const SDL_Rect& b = zone.rect;
        const int forward = sign * (horizontal ? (b.x + b.w / 2) - (a.x + a.w / 2)
                                               : (b.y + b.h / 2) - (a.y + a.h / 2));
        // Écart entre les bords sur l'axe perpendiculaire : 0 si les cartes se font face.
        const int gap = horizontal
            ? std::max({b.y - (a.y + a.h), a.y - (b.y + b.h), 0})
            : std::max({b.x - (a.x + a.w), a.x - (b.x + b.w), 0});
        const int offset = std::abs(horizontal ? (b.y + b.h / 2) - (a.y + a.h / 2)
                                               : (b.x + b.w / 2) - (a.x + a.w / 2));
        if (forward <= 4) continue;
        if (horizontal && gap > 0) continue;
        const long cost = forward * 4L + gap * 12L + offset;
        if (cost < bestCost) {
            bestCost = cost;
            best = zone.id;
        }
    }
    return best;
}

void App::toast(const std::string& message) {
    toast_ = message;
    toastAt_ = SDL_GetTicks();
    toastUntil_ = toastAt_ + 3200;
}

void App::ask(const std::string& title, const std::string& message,
              std::vector<std::string> options, Choice choice, bool danger) {
    dialog_ = std::make_unique<Dialog>();
    dialog_->title = title;
    dialog_->message = message;
    dialog_->options = std::move(options);
    dialog_->choice = std::move(choice);
    dialog_->danger = danger;
    zones_.clear();
}

void App::askText(const std::string& title, const std::string& guide, const std::string& initial,
                  std::size_t maxBytes, bool secret, TextResult result) {
#ifdef PAWS_SWITCH
    SwkbdConfig keyboard{};
    if (R_FAILED(swkbdCreate(&keyboard, 0))) {
        toast("Clavier indisponible");
        return;
    }
    if (secret) swkbdConfigMakePresetPassword(&keyboard);
    else swkbdConfigMakePresetDefault(&keyboard);
    swkbdConfigSetHeaderText(&keyboard, tr(title).c_str());
    swkbdConfigSetGuideText(&keyboard, tr(guide).c_str());
    if (!initial.empty()) swkbdConfigSetInitialText(&keyboard, initial.c_str());
    swkbdConfigSetStringLenMax(&keyboard, static_cast<u32>(maxBytes));
    std::vector<char> buffer(maxBytes * 4 + 1, '\0');
    const Result status = swkbdShow(&keyboard, buffer.data(), buffer.size());
    swkbdClose(&keyboard);
    if (R_SUCCEEDED(status) && buffer[0] != '\0') result(buffer.data());
    std::fill(buffer.begin(), buffer.end(), '\0');
#else
    dialog_ = std::make_unique<Dialog>();
    dialog_->title = title;
    dialog_->message = guide;
    dialog_->options = {"Retour", "Valider"};
    dialog_->focus = 1;
    dialog_->text = true;
    dialog_->secret = secret;
    dialog_->result = std::move(result);
    reader_.beginText(initial, maxBytes);
    zones_.clear();
#endif
}

void App::updateDialog(const Input& input) {
    int chosen = -1;
    bool close = false;
    const int count = static_cast<int>(dialog_->options.size());
    if (input.pressed) {
        const int id = hit(input.x, input.y);
        if (id >= 0 && id < count) dialog_->focus = id;
    }
    if (input.tapped) {
        const int id = hit(input.x, input.y);
        if (id >= 0 && id < count) chosen = id;
        else close = !dialog_->text;
    } else if (input.action == Action::Back) {
        close = true;
    } else if (input.action == Action::Confirm) {
        chosen = dialog_->focus;
    } else if (input.direction() && count > 1) {
        const bool back = input.action == Action::Left || input.action == Action::Up;
        dialog_->focus = (dialog_->focus + (back ? count - 1 : 1)) % count;
        audio.play("cran");
    }
    if (chosen < 0 && !close) return;
    audio.play(close ? "retour" : "valide");
    // Le retour peut ouvrir un autre dialogue : on libère celui-ci d'abord.
    const std::unique_ptr<Dialog> dialog = std::move(dialog_);
    zones_.clear();
    if (dialog->text) {
        std::string value = reader_.typed();
        reader_.endText();
        if (chosen == 1 && !value.empty()) dialog->result(value);
        std::fill(value.begin(), value.end(), '\0');
    } else if (chosen >= 0 && dialog->choice) {
        dialog->choice(chosen);
    }
}

// Le chat remplit l'écran et pose la question.
void App::drawDialog() {
    const Theme& t = theme();
    zone({0, 0, ScreenWidth, ScreenHeight}, 9999);
    gfx.round({0, 0, ScreenWidth, ScreenHeight}, 0, t.deep);
    const int count = static_cast<int>(dialog_->options.size()), rows = (count + 1) / 2;
    constexpr int Left = 160, Width = 960, Gap = 12;
    const int message = gfx.paragraphHeight(dialog_->message, Width, 20), field = dialog_->text ? 80 : 0;
    const int height = rows > 1 ? 74 : 88, buttons = 690 - message - 18 - rows * (height + Gap) + Gap, end = buttons - 30 - field;

    // Plus la question est longue, plus la bouche est plate.
    const std::string words = upper(tr(dialog_->title));
    const float natural = 890 / (std::max(6.0F, gfx.textWidth(words, 100, Title) / 42.0F) * 0.3F);
    const float mouth = std::clamp(natural, 112.0F, std::min(290.0F, end - 200.0F));
    const float top = std::max(200.0F, 200 + (end - 200 - mouth) / 2);
    const bool question = dialog_->danger || (!words.empty() && words.find('?') != std::string::npos);
    const Jaw jaw = dialog_->text ? Jaw::Flat : question ? Jaw::Pout : Jaw::Grin;
    const SDL_Color eye = SDL_Color{t.eye.r, t.eye.g, t.eye.b, 255};
    const int middle = static_cast<int>(top) - 97;
    for (const int side : {-1, 1}) {
        gfx.circle(640 + side * 169, middle, 78, eye);
        gfx.circle(640 + side * 169 + 6, middle + 14, 37, t.deep);
        gfx.circle(640 + side * 169 + 18, middle + 2, 9, ink::Cream);
    }
    gfx.triangle({606, top - 54}, {674, top - 54}, {640, top - 14}, ink::Pink);
    const SDL_FRect lips{95, top, 1090, mouth};
    gfx.mouth(lips, jaw, t.jaw);
    gfx.teeth(words, lips, jaw, t.teeth, 0.12F, 0.09F, letters(words) < 12 ? 0.12F : 0.075F);

    if (dialog_->text) {
        const SDL_Rect box{Left, end + 8, Width, 64};
        const SDL_Color word = tile(*this, box, t.card);
        std::string value = reader_.typed();
        if (dialog_->secret) value = std::string(std::min<std::size_t>(value.size(), 40), '*');
        if (now_ / 500 % 2 == 0) value += "|";
        gfx.middle(value, box.x + 24, box.y + 32, 24, word, Align::Left, Bold, Width - 48);
    }
    for (int i = 0; i < count; ++i) {
        // Seule sur sa ligne, la dernière proposition la remplit.
        const bool alone = i == count - 1 && count % 2 == 1;
        const int width = alone ? Width : (Width - Gap) / 2;
        const SDL_Rect rect{Left + i % 2 * (width + Gap), buttons + i / 2 * (height + Gap), width, height};
        const bool focused = i == dialog_->focus, danger = dialog_->danger && i == count - 1;
        const SDL_Color word = tile(*this, rect, !focused ? t.raised : danger ? t.action : t.accent);
        gfx.middle(dialog_->options[i], rect.x + 28, rect.y + height / 2, 42, word, Align::Left, Title, width - (focused ? 110 : 56));
        if (focused) key(*this, "A", rect.x + width - 46, rect.y + height / 2, 21, word, danger ? t.action : t.accent);
        zone(rect, i);
    }
    gfx.paragraph(dialog_->message, Left, 690 - message, Width, 20, t.onDeep, 0, Align::Center);
}
