#include "app.hpp"
#include "screens.hpp"
#include "strong_engine.hpp"
#include "widgets.hpp"

#include <algorithm>
#include <cmath>
#include <climits>
#include <set>

#ifdef PAWS_SWITCH
#include <switch.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>

#include <cstdlib>
#endif

namespace { constexpr Uint32 WakeMs = 1120; }  // le temps d'ouvrir les yeux et de sourire

bool App::initialize(const AppPaths& paths, bool hidden, bool network, std::string& error) {
    settings.load(paths.data);
    saved.load(paths.data);
    history.load(paths.data);
    revisions.load(paths.data);
    daily.load(paths.data);
    skills.load(paths.data);
    achievements.load(paths.data);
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
    motion.still = !settings.animations;
    applySkin();
    lichess = std::make_unique<lichess::LichessClient>(paths.data + "/lichess_token.txt");
    if (network) {
        if (!http.initialize() || !lichess->initialize(warning)) toast("Réseau indisponible");
    }
    updater.initialize(paths.program, network);
    screens_.push_back(makeHomeScreen());
    if (!settings.tutorialSeen) screens_.push_back(makeTutorialScreen());
    openedAt_ = SDL_GetTicks();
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
    const Theme* before = &gfx.theme();
    for (const Theme& theme : themes()) {
        if (settings.theme == theme.key) gfx.setTheme(theme);
    }
    if (now_ > 0 && !motion.still && before != &gfx.theme()) coat_ = before, coatAt_ = 0;
}

SDL_FPoint App::gesture() {
    if (motion.still) return {0, 0};
    const float pi = 3.14159265F, u = static_cast<Sint32>(now_ - moodAt_) / 1000.0F, seconds = now_ / 1000.0F;
    const float musing = motion.glide("pense", now_ - thoughtAt_ < 100 ? 1.0F : 0.0F, 260);
    SDL_FPoint move{musing * 5 * std::sin(seconds * 1.9F), musing * 0.012F * (1 - std::cos(seconds * 3.8F))};
    const auto ramp = [u](float from, float to) { const float k = std::clamp((u - from) / (to - from), 0.0F, 1.0F); return k * k * (3 - 2 * k); };
    if (u < 0) return move;
    switch (mood_) {
        case Mood::Startled: move.y += 0.075F * std::sin(pi * std::min(1.0F, u / 0.3F)); break;
        case Mood::Laughing: move.y += u < 1.1F ? 0.045F * std::fabs(std::sin(u * pi * 5)) * (1 - u / 1.1F) : 0; break;
        case Mood::Sorry: move.y -= 0.07F * ramp(0, 0.35F) * (1 - ramp(1.3F, 1.8F)); break;
        case Mood::Happy: move.y += u < 0.7F ? (u < 0.35F ? 0.065F : 0.035F) * std::fabs(std::sin(pi * u / 0.35F)) : 0; break;
        default: break;
    }
    return move;
}

bool App::eyesShut() const { return lively && !motion.still && (asleep() || now_ % 4300 < 130 || (now_ + 1900) % 9700 < 110); }

void App::drawFace(float eyes, float smile) {
    const float x = ScreenWidth / 2.0F, y = ScreenHeight / 2.0F, k = tall() ? 0.7F : 1.0F;
    gfx.fill({0, 0, ScreenWidth, ScreenHeight}, ink::Night);
    for (const int side : {-1, 1}) {
        if (eyes <= 0.02F) break;
        const SDL_FPoint eye{x + side * 170 * k, y - 120 * k};
        const Gfx::Squashed lids(gfx, eye, 1, eyes);
        const auto disc = [&](float cx, float cy, float radius, SDL_Color color) {
            std::vector<SDL_FPoint> points;
            for (int i = 0; i < 40; ++i) points.push_back({cx + radius * std::cos(i * 0.15707963F), eye.y + (cy + radius * std::sin(i * 0.15707963F) - eye.y) * eyes});
            gfx.polygon(points, color);
        };
        disc(eye.x, eye.y, 86 * k, theme().accent);
        disc(eye.x, eye.y + 14 * k, 36 * k, ink::Night);
    }
    if (smile <= 0.02F) return;
    const SDL_FRect mouth{x - 350 * k, y + 20 * k, 700 * k, 230 * k};
    const Gfx::Squashed grin(gfx, {x, mouth.y + mouth.h * 0.4F}, smile, smile);
    gfx.mouth(mouth, Jaw::Grin, ink::Red, 0.2F);
    for (int i = 0; i < 8; ++i) gfx.tooth(mouth, Jaw::Grin, 0.2F, 0.08F + i * 0.105F + 0.004F, 0.08F + (i + 1) * 0.105F - 0.004F, 12 * k, ink::Cream);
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
    constexpr Uint32 Closing = 800;  // tout s'efface, et le sourire reste en dernier
    audio.skipWaiting();
    audio.music(false);
    audio.play("aurevoir");
    audio.fadeOut(Closing);
    const Uint32 start = SDL_GetTicks();
    for (Uint32 age = 0; age < Closing; age = SDL_GetTicks() - start) {
        gfx.begin();
        if (Screen* screen = top()) screen->draw(*this);
        if (age < 260 || motion.still) gfx.fill({0, 0, ScreenWidth, ScreenHeight}, withAlpha(ink::Night, static_cast<Uint8>(std::min(255U, age * 255 / 260))));
        else drawFace(1 - Motion::ease((age - 260) / 180.0F), age < 620 ? 1 : 1 - Motion::ease((age - 620) / 170.0F));
        gfx.present();
        SDL_Delay(8);
    }
}

void App::toggled(bool on) {
    audio.stop("valide");
    audio.play(on ? "marche" : "arret");
}

bool App::frame(const Input& raw) {
    now_ = step > 0 ? now_ + step : SDL_GetTicks();
    plainLetters = !settings.localNotation;
    const bool acted = raw.action != Action::None || raw.pressed || raw.tapped;
    motion.tick(now_, acted);
    if (touchedAt_ == 0) touchedAt_ = now_;
    if (acted) {
        if (asleep()) feel(Mood::Startled);
        touchedAt_ = now_;
        if (now_ - openedAt_ < WakeMs) openedAt_ = now_ - WakeMs;  // qui va vite n'attend pas
    }
    if (passage.running() && (raw.action != Action::None || raw.pressed)) {  // qui va vite n'attend pas
        passage.stop();
        audio.stop("passage-");
    }
    if (raw.quit) running_ = false;
    if (gfx.fit()) {  // la page a changé de forme : le téléphone a tourné
        arrange();
        zones_.clear();
        motion.clear();
        passage.stop();
    }
    http.update();
    updater.update();
    if (lichess) {
        lichess->update();
        online.process(*this);
    }
    if (stray(raw)) {
        // Rien : ce qui est sous le doigt vient d'apparaître.
    } else if (dialog_) {
        updateDialog(raw);
    } else if (Screen* screen = top()) {
        Input input = raw;
        if (input.tapped) {
            const int id = hit(input.x, input.y);
            if (id != INT_MIN && id < 0) {
                input.action = static_cast<Action>(-id);
                input.player = 0;
                input.direct = true;
                input.tapped = false;
            }
        }
        screen->update(*this, input);
    }
    applyPending();
    if (reader_.paired() && std::none_of(screens_.begin(), screens_.end(), [](const auto& screen) { return screen->twoPads(); })) reader_.unpair();
    if (screens_.empty()) running_ = false;
    if (!running_) return false;

    // Pendant un passage, la page se dessine à part ; c'est lui qui la montre.
    const bool passing = passage.running() && gfx.paper(1);
    const bool opening = !passing && !motion.still && now_ - openedAt_ < WakeMs && gfx.paper(1);
    // D'abord le choix se voit dans l'ancienne robe (0), puis tous les dessins se refont dans la nouvelle (1) : la couleur ne part qu'une fois prête (2).
    if (coatAt_ == 2) coatAt_ = now_;
    const float dyed = coat_ == nullptr || passing ? 1 : coatAt_ < 2 ? 0 : (now_ - coatAt_) / 420.0F;
    if (dyed >= 1) coat_ = nullptr;
    const Theme& worn = theme();
    const bool waiting = coat_ != nullptr && coatAt_ == 0 && !opening;
    if (waiting) {
        gfx.setCoat(*coat_);
    } else if (coat_ != nullptr && !opening && gfx.paper(1)) {  // la page dans la robe d'avant, puis la même dans la nouvelle
        gfx.setCoat(*coat_);
        gfx.begin();
        paint();
        gfx.setCoat(worn);
        gfx.paper(0);
    }
    gfx.begin();
    zones_.clear();
    pose = {};
    moving.rect = {};
    paint();
    if (moving.rect.w > 0) {
        gfx.clip(&moving.clip);
        outline(*this, moving.rect);
        gfx.clip(nullptr);
    }
    if (passing) {
        motion.settle();
        passage.arrived(*this);
        gfx.screen();
        gfx.begin();
        passage.draw(*this, step > 0 ? now_ : SDL_GetTicks());
    }
    if (opening) {  // deux yeux s'ouvrent dans le noir, puis un sourire, et la page derrière lui
        const float u = (now_ - openedAt_) / 1000.0F;
        gfx.screen();
        gfx.surround(ink::Night);
        gfx.begin();
        drawFace(Motion::ease((u - 0.12F) / 0.26F), Motion::ease((u - 0.36F) / 0.26F));
        if (u > 0.78F) gfx.lens(1, Motion::ease((u - 0.78F) / 0.34F));
    } else if (waiting) {
        gfx.setCoat(worn);
        coatAt_ = 1;
    } else if (coat_ != nullptr) {  // la nouvelle couleur part du chat choisi, et gagne toute la page
        const SDL_FRect whole{0, 0, static_cast<float>(ScreenWidth), static_cast<float>(ScreenHeight)};
        const auto chosen = middleOf(static_cast<int>(&theme() - themes().data()));  // son numéro est celui de la robe
        const SDL_FPoint from = chosen ? SDL_FPoint{static_cast<float>(chosen->x), static_cast<float>(chosen->y)} : SDL_FPoint{whole.w / 2, whole.h / 2};
        const float far = std::hypot(std::max(from.x, whole.w - from.x), std::max(from.y, whole.h - from.y)) + 2;
        gfx.screen();
        gfx.begin();
        gfx.scrap(1, whole, whole);
        gfx.scoop(0, from, from, std::max(2.0F, far * dyed * dyed * (3 - 2 * dyed)), 1);
        if (coatAt_ == 1) coatAt_ = 2;
    }
    // La valse suit les quatre notes de l'ouverture.
    audio.music(!top()->quiet && now_ - openedAt_ > 1150);
    if (dialog_) {
        zones_.clear();
        if (asked_ != dialog_.get()) askedAt_ = now_;
        const float open = motion.still ? 1 : (now_ - askedAt_) / 170.0F;
        if (open < 1 && gfx.paper(1)) {  // la question s'ouvre comme une bouche
            gfx.begin();
            drawDialog();
            gfx.screen();
            gfx.lens(1, Motion::ease(open));
        } else {
            drawDialog();
        }
    } else if (!passing && now_ - answeredAt_ < 130) {
        gfx.lens(1, 1 - Motion::ease((now_ - answeredAt_) / 130.0F));
    }
    asked_ = dialog_.get();
    const bool home = screens_.size() == 1;
    if (now_ - achievementsAt_ >= 1000) {
        achievementsAt_ = now_;
        achievements.watch(*this);
#ifdef __EMSCRIPTEN__
        // Une version plus récente est en ligne : la page se recharge au menu, une fois l'annonce lue.
        static bool renewing = false;
        if (home && !dialog_ && EM_ASM_INT({ return Module.neuve ? 1 : 0; }) != 0) {
            if (renewing) EM_ASM({ Module.renouvelle(); });
            else toast(tr("Nouvelle version, un instant"));
            renewing = true;
        }
#endif
        if (home && !toasting() && !dialog_) {
            gatherNews(*this);
            if (!news.empty()) {
                toast(news.front().text);
                if (news.front().success >= 0 || news.front().skill >= 0) audio.play("etoile", 1, 1.26F);
                news.erase(news.begin());
            }
        }
    }
    if (toasting() && passing) {  // elle attend que le chat soit passé
        slideAt_ = now_;
        if (static_cast<Sint32>(toastUntil_ - now_) < 2000) toastUntil_ = now_ + 2000;
    } else if (toasting()) {
        drawToast(home);
    }
    gfx.present();
    return true;
}

void App::paint() {
    // Au menu, le chat fait de la place à la notification.
    const bool above = screens_.size() == 1;
    SafeTop = Notch + (above ? static_cast<int>(std::lround(NoticeHeight * noticeOpen())) : 0);
    noticeSpot = {};
    arrange();
    lower(0);
    top()->draw(*this);
    lower(0);
}

float App::noticeOpen() const {
    if (!toasting() || passage.running()) return 0;
    if (motion.still) return 1;
    const float since = std::max(0, static_cast<Sint32>(now_ - slideAt_)) / 220.0F, left = static_cast<Sint32>(toastUntil_ - now_) / 200.0F;
    return Motion::ease(std::min(1.0F, since)) * std::min(1.0F, left);
}

// Au menu principal, une nouvelle s'ouvre en haut, sans toucher le chat. Ailleurs, une réponse prend un instant la place des touches.
void App::drawToast(bool home) {
    const float open = noticeOpen();
    if (open <= 0) return;
    const Theme& t = theme();
    const auto words = [&](const SDL_Rect& rect, SDL_Color ink) {
        const int room = rect.w - 40;
        if (gfx.textWidth(toast_, 21, Bold) <= room) return void(gfx.middle(toast_, rect.x + rect.w / 2, rect.y + rect.h / 2, 21, ink, Align::Center, Bold));
        const int height = gfx.paragraphHeight(toast_, room, 18);
        gfx.paragraph(toast_, rect.x + 20, rect.y + (rect.h - height) / 2, room, 18, ink, 0, Align::Center, Bold);
    };
    if (home) {  // au-dessus du chat, sur toute sa largeur, depuis le haut de l'écran
        const int width = tall() ? ScreenWidth : 864, height = Notch + NoticeHeight, y = static_cast<int>(std::lround(height * (open - 1)));
        gfx.fill({0, y, width, height}, t.accent);
        gfx.fill({0, y + height - 4, width, 4}, t.deep);
        return words({0, y + Notch, width, NoticeHeight - 4}, t.onAccent);
    }
    const bool board = noticeSpot.w > 0 && noticeSpot.x == SidePanel.x;
    SDL_Rect whole = noticeSpot;
    if (whole.w == 0 || dialog_) whole = tall() ? SDL_Rect{0, place.keys, ScreenWidth, ScreenHeight - place.keys} : SDL_Rect{26, 658, 1228, 54};
    const int height = static_cast<int>(std::lround(whole.h * open));
    const Gfx::Clipped clipped(gfx, {whole.x, whole.y + whole.h - height, whole.w, height});
    gfx.fill(whole, board ? t.accent : t.deep);
    words({whole.x, whole.y, whole.w, std::min(whole.h, 84)}, board ? t.onAccent : t.accent);
}

void App::announce(News one) {
    if (std::any_of(news.begin(), news.end(), [&](const News& other) { return other.text == one.text; })) return;
    news.push_back(std::move(one));
    if (news.size() > 4) news.erase(news.begin());
}

void App::push(std::unique_ptr<Screen> screen) {
    audio.play("valide");
    auto shared = std::make_shared<std::unique_ptr<Screen>>(std::move(screen));
    pending_.push_back([this, shared] {
        screens_.push_back(std::move(*shared));
        backwards_ = false;
    });
}

void App::pop() {
    audio.stop("valide");
    audio.play("retour");
    pending_.push_back([this] {
        if (!screens_.empty()) screens_.pop_back();
        backwards_ = true;
        if (Screen* screen = top()) screen->resumed(*this);
    });
}

void App::home() {
    audio.stop("valide");
    audio.play("retour");
    pending_.push_back([this] {
        while (screens_.size() > 1) screens_.pop_back();
        backwards_ = true;
        if (Screen* screen = top()) screen->resumed(*this);
    });
}

void App::leave(const std::string& question, const std::string& message) {
    if (!nested()) return pop();
    ask(question, message, {"Rester ici", "Page précédente", "Menu principal"}, [this](int choice) {
        if (choice == 1) pop();
        if (choice == 2) home();
    });
}

bool App::stray(const Input& input) {
    if (!input.tapped) return false;
    const void* on = dialog_ ? static_cast<const void*>(dialog_.get()) : top();
    const int id = hit(input.x, input.y);
    const bool again = tap_.at != 0 && now_ - tap_.at < 380 && std::abs(input.x - tap_.x) < 48 && std::abs(input.y - tap_.y) < 48;
    const bool other = again && (id != tap_.id || on != tap_.on);
    if (!other) tap_ = {input.x, input.y, id, now_, on};
    return sureTaps && other;
}

void App::completed() {
    const std::function<void()> done = top()->onDone;
    pop();
    if (done) done();
}

void App::replace(std::unique_ptr<Screen> screen, bool back) {
    audio.play(back ? "retour" : "valide");
    auto shared = std::make_shared<std::unique_ptr<Screen>>(std::move(screen));
    pending_.push_back([this, shared, back] {
        if (!screens_.empty()) screens_.pop_back();
        screens_.push_back(std::move(*shared));
        backwards_ = back;
    });
}

void App::applyPending() {
    if (pending_.empty()) return;
    std::vector<std::function<void()>> operations;
    operations.swap(pending_);
    audio.skipWaiting();
    if (!motion.still && top() != nullptr) passage.leave(*this);
    backwards_ = false;
    const std::size_t before = screens_.size();
    for (const auto& operation : operations) operation();
    if (top() != nullptr) passage.enter(backwards_);
    if (passage.running()) {
        if (before != screens_.size() && std::min(before, screens_.size()) == 1) {
            // Vers le menu ou depuis lui, le bruit du chat qui passe remplace celui de la touche.
            for (const char* click : {"valide", "retour", "miaou"}) audio.stop(click);
            audio.play(backwards_ ? "passage-retour" : "passage-aller");
        } else {
            audio.play("passage-leger");  // entre deux pages, à peine un frôlement sous la touche
        }
    }
    motion.clear();
    zones_.clear();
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
    if (!toasting()) slideAt_ = SDL_GetTicks();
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
#ifdef __EMSCRIPTEN__
    (void)secret;
    // Le champ du navigateur, qui ouvre de lui-même le clavier d'un téléphone.
    char* typed = static_cast<char*>(EM_ASM_PTR({
        const text = window.prompt(UTF8ToString($0), UTF8ToString($1));
        return text ? stringToNewUTF8(text.trim()) : 0;
    }, (tr(title) + "\n" + tr(guide)).c_str(), initial.c_str()));
    if (typed == nullptr) return;
    std::string value = typed;
    std::fill(typed, typed + value.size(), '\0');
    std::free(typed);
    if (!value.empty() && value.size() <= maxBytes) result(value);
    std::fill(value.begin(), value.end(), '\0');
#elif defined(PAWS_SWITCH)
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
        else close = !dialog_->text;  // à côté, ou « Fermer »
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
    if (!motion.still && gfx.paper(1)) {
        gfx.begin();
        drawDialog();
        gfx.screen();
        answeredAt_ = now_;
    }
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
    if (tall()) return drawTallDialog();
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
        gfx.middle(dialog_->options[i], rect.x + 28, rect.y + height / 2, 42, word, Align::Left, Title, width - (focused && !Web ? 110 : 56));
        if (focused) key(*this, "A", rect.x + width - 46, rect.y + height / 2, 21, word, danger ? t.action : t.accent);
        zone(rect, i);
    }
    gfx.paragraph(dialog_->message, Left, 690 - message, Width, 20, t.onDeep, 0, Align::Center);
    if (dialog_->closable()) backButton(*this, "Fermer", true);
}

// À la verticale : le chat pose la question en haut, les réponses s'empilent sous le pouce.
bool App::Dialog::closable() const {
    static const std::set<std::string> stay = {"Rester", "Rester ici", "Rester connecté", "Continuer", "Continuer à jouer", "Garder", "Refuser", "Retour", "Réessayer"};
    return !text && !options.empty() && stay.count(options.front()) == 0;
}

void App::drawTallDialog() {
    const Theme& t = theme();
    zone({0, 0, ScreenWidth, ScreenHeight}, 9999);
    gfx.fill({0, 0, ScreenWidth, ScreenHeight}, t.deep);
    constexpr int Margin = 20, Gap = 10, Height = 78;
    const int width = ScreenWidth - 2 * Margin, count = static_cast<int>(dialog_->options.size());
    const int buttons = ScreenHeight - SafeBottom - 24 - count * (Height + Gap) + Gap;
    const int text = gfx.paragraphHeight(dialog_->message, width, 23), message = buttons - 30 - text;

    const std::string words = upper(tr(dialog_->title));
    const float natural = 500 / (std::max(5.0F, gfx.textWidth(words, 100, Title) / 42.0F) * 0.24F);
    const float mouth = std::clamp(natural, 84.0F, 230.0F), room = static_cast<float>(message - 40 - SafeTop);
    const float top = SafeTop + (room - 150 - mouth) / 2 + 150;
    const bool question = dialog_->danger || (!words.empty() && words.find('?') != std::string::npos);
    const Jaw jaw = question ? Jaw::Pout : Jaw::Grin;
    const SDL_Color eye{t.eye.r, t.eye.g, t.eye.b, 255};
    const int middle = static_cast<int>(top) - 84, x = ScreenWidth / 2;
    for (const int side : {-1, 1}) {
        gfx.circle(x + side * 122, middle, 62, eye);
        gfx.circle(x + side * 122 + 5, middle + 11, 29, t.deep);
        gfx.circle(x + side * 122 + 14, middle + 2, 7, ink::Cream);
    }
    gfx.triangle({x - 27.0F, top - 46}, {x + 27.0F, top - 46}, {static_cast<float>(x), top - 14}, ink::Pink);
    const SDL_FRect lips{14, top, ScreenWidth - 28.0F, mouth};
    gfx.mouth(lips, jaw, t.jaw);
    gfx.teeth(words, lips, jaw, t.teeth, 0.12F, 0.09F, letters(words) < 12 ? 0.12F : 0.06F);

    gfx.paragraph(dialog_->message, Margin, message, width, 23, t.onDeep, 0, Align::Center);
    if (dialog_->closable()) backButton(*this, "Fermer", true);
    for (int i = 0; i < count; ++i) {
        const SDL_Rect rect{Margin, buttons + i * (Height + Gap), width, Height};
        const bool focused = i == dialog_->focus, danger = dialog_->danger && i == count - 1;
        const SDL_Color word = tile(*this, rect, danger && focused ? t.action : focused ? t.accent : t.raised);
        gfx.middle(dialog_->options[static_cast<std::size_t>(i)], x, rect.y + Height / 2, 40, word, Align::Center, Title, width - 40);
        zone(rect, i);
    }
}
