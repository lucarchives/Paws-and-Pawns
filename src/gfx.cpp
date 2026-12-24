#include "gfx.hpp"
#include "lang.hpp"

#include <utility>
#include <tuple>
#include <fstream>
#include <SDL_image.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

#ifdef PAWS_SWITCH
#include <switch.h>
#endif

namespace {

constexpr int DiscSize = 128;

SDL_Texture* alphaTexture(SDL_Renderer* renderer, int size, float (*alpha)(float, float)) {
    std::vector<Uint32> pixels(static_cast<std::size_t>(size) * size);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float value = std::clamp(alpha(x + 0.5F, y + 0.5F), 0.0F, 1.0F);
            pixels[static_cast<std::size_t>(y) * size + x] =
                0x00FFFFFFU | (static_cast<Uint32>(value * 255.0F) << 24);
        }
    }
    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                             SDL_TEXTUREACCESS_STATIC, size, size);
    if (texture == nullptr) return nullptr;
    SDL_UpdateTexture(texture, nullptr, pixels.data(), size * 4);
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    return texture;
}

float discAlpha(float x, float y) {
    const float r = DiscSize / 2.0F;
    return r - std::hypot(x - r, y - r);
}

const char* pieceFiles[2][6] = {
    {"wp.png", "wn.png", "wb.png", "wr.png", "wq.png", "wk.png"},
    {"bp.png", "bn.png", "bb.png", "br.png", "bq.png", "bk.png"}};

void tint(SDL_Texture* texture, SDL_Color color) {
    SDL_SetTextureColorMod(texture, color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(texture, color.a);
}

// Réduction par moyenne de blocs : évite le crénelage des images de 300 px.
SDL_Surface* halve(SDL_Surface* source) {
    SDL_Surface* target = SDL_CreateRGBSurfaceWithFormat(
        0, source->w / 2, source->h / 2, 32, SDL_PIXELFORMAT_ARGB8888);
    if (target == nullptr) return nullptr;
    for (int y = 0; y < target->h; ++y) {
        auto* output = reinterpret_cast<Uint32*>(static_cast<Uint8*>(target->pixels) + y * target->pitch);
        for (int x = 0; x < target->w; ++x) {
            unsigned a = 0, r = 0, g = 0, b = 0;
            for (int dy = 0; dy < 2; ++dy) {
                const auto* input = reinterpret_cast<const Uint32*>(
                    static_cast<const Uint8*>(source->pixels) + (2 * y + dy) * source->pitch);
                for (int dx = 0; dx < 2; ++dx) {
                    const Uint32 pixel = input[2 * x + dx];
                    const unsigned alpha = pixel >> 24;
                    a += alpha;
                    r += ((pixel >> 16) & 255) * alpha;
                    g += ((pixel >> 8) & 255) * alpha;
                    b += (pixel & 255) * alpha;
                }
            }
            output[x] = a == 0 ? 0 : ((a / 4) << 24) | ((r / a) << 16) | ((g / a) << 8) | (b / a);
        }
    }
    return target;
}

}  // namespace

bool Gfx::initialize(const std::string& assetDirectory, bool hidden, std::string& error) {
    assets_ = assetDirectory;
    const auto fail = [&](const char* reason) {
        error = reason;
        shutdown();
        return false;
    };
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) return fail(SDL_GetError());
    if (TTF_Init() != 0) return fail(TTF_GetError());
    if ((IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG) == 0) return fail(IMG_GetError());
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
#ifdef PAWS_SWITCH
    const Uint32 flags = SDL_WINDOW_FULLSCREEN_DESKTOP;
#else
    const Uint32 flags = hidden ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE;
#endif
    window_ = SDL_CreateWindow("Paws and Pawns", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               ScreenWidth, ScreenHeight, flags);
    if (window_ == nullptr) return fail(SDL_GetError());
    if (!hidden) {
        renderer_ = SDL_CreateRenderer(window_, -1,
                                       SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    }
    if (renderer_ == nullptr) renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    if (renderer_ == nullptr) return fail(SDL_GetError());
    SDL_RenderSetLogicalSize(renderer_, ScreenWidth, ScreenHeight);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    disc_ = alphaTexture(renderer_, DiscSize, discAlpha);
    if (disc_ == nullptr) return fail(SDL_GetError());
    if (!drawings_.load(assets_ + "/dessins.txt", error)) {
        shutdown();
        return false;
    }
    updateScale();
    findSystemFonts();
    if (font(20, Plain) == nullptr || font(20, Bold) == nullptr || font(20, Title) == nullptr) return fail(TTF_GetError());
    for (int color = 0; color < 2; ++color) {
        for (int i = 0; i < 6; ++i) {
            pieces_[color][i] = loadImage(assets_ + "/images/pieces/classique/" + pieceFiles[color][i], 150, error);
            if (pieces_[color][i] == nullptr) {
                shutdown();
                return false;
            }
        }
    }
    return true;
}

void Gfx::shutdown() {
    clearLabels();
    clearFonts();
    clearSprites();
    for (auto& side : pieces_) {
        for (SDL_Texture*& texture : side) {
            if (texture != nullptr) SDL_DestroyTexture(texture);
            texture = nullptr;
        }
    }
    for (auto& [key, texture] : images_) {
        if (texture != nullptr) SDL_DestroyTexture(texture);
    }
    images_.clear();
    for (SDL_Texture** texture : {&disc_, &board_}) {
        if (*texture != nullptr) SDL_DestroyTexture(*texture);
        *texture = nullptr;
    }
    if (renderer_ != nullptr) SDL_DestroyRenderer(renderer_);
    if (window_ != nullptr) SDL_DestroyWindow(window_);
    renderer_ = nullptr;
    window_ = nullptr;
    if (TTF_WasInit()) TTF_Quit();
#ifdef PAWS_SWITCH
    if (!systemFonts_.empty()) plExit();
    systemFonts_.clear();
#endif
    IMG_Quit();
}

SDL_Texture* Gfx::loadImage(const std::string& path, int size, std::string& error) {
    SDL_Surface* loaded = IMG_Load(path.c_str());
    if (loaded == nullptr) {
        error = say("Image illisible : {0}", {path});
        return nullptr;
    }
    SDL_Surface* surface = SDL_ConvertSurfaceFormat(loaded, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(loaded);
    while (surface != nullptr && surface->w >= size * 2) {
        SDL_Surface* smaller = halve(surface);
        SDL_FreeSurface(surface);
        surface = smaller;
    }
    if (surface == nullptr) {
        error = SDL_GetError();
        return nullptr;
    }
    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer_, surface);
    SDL_FreeSurface(surface);
    if (texture == nullptr) error = SDL_GetError();
    else SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    return texture;
}

bool Gfx::applySkin(const TexturePackManager& packs, const BoardStyle& board,
                    const std::string& pieces, std::string& error) {
    if (board_ != nullptr) SDL_DestroyTexture(board_);
    board_ = nullptr;
    style_ = &board;
    const std::string custom = packs.activeAssetPath("board.png");
    if (!custom.empty()) board_ = loadImage(custom, 800, error);
    else if (board.textured) board_ = loadImage(assets_ + "/images/boards/" + board.key + ".png", 800, error);
    cats_ = pieces == "chats";
    for (int color = 0; color < 2; ++color) {
        for (int i = 0; i < 6; ++i) {
            const std::string file = packs.activeAssetPath(std::string("Pieces/") + pieceFiles[color][i]);
            SDL_Texture* texture = file.empty() ? nullptr : loadImage(file, 150, error);
            if (texture != nullptr) cats_ = false;  // un skin complète le jeu classique
            if (texture == nullptr && pieces != "chats") {
                texture = loadImage(assets_ + "/images/pieces/" + pieces + "/" + pieceFiles[color][i], 150, error);
            }
            if (texture == nullptr) continue;  // on garde l'ancienne image
            SDL_DestroyTexture(pieces_[color][i]);
            pieces_[color][i] = texture;
        }
    }
    return error.empty();
}

void Gfx::image(const std::string& name, const SDL_Rect& rect, Uint8 alpha) {
    auto found = images_.find(name);
    if (found == images_.end()) {
        std::string error;  // image absente : rien n'est dessiné
        found = images_.emplace(name, loadImage(assets_ + "/images/" + name + ".png", 256, error)).first;
    }
    if (found->second == nullptr) return;
    SDL_SetTextureAlphaMod(found->second, alpha);
    SDL_RenderCopy(renderer_, found->second, nullptr, &rect);
}

void Gfx::clearSprites() {
    for (auto& [key, sprite] : sprites_) if (sprite.texture != nullptr) SDL_DestroyTexture(sprite.texture);
    sprites_.clear();
}

void Gfx::setTheme(const Theme& theme) {
    theme_ = &theme;
    clearSprites();
}

namespace {

std::string number(float value) { return std::to_string(std::lround(value * 64)); }

bool dark(SDL_Color color) { return color.r * 3 + color.g * 6 + color.b < 1100; }
bool same(SDL_Color a, SDL_Color b) { return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b) < 36; }

}  // namespace

void Gfx::copy(SDL_Texture* texture, SDL_FRect target) {
    if (!turned_) {
        if (mirrored_) SDL_RenderCopyExF(renderer_, texture, nullptr, &target, 0, nullptr, SDL_FLIP_HORIZONTAL);
        else SDL_RenderCopyF(renderer_, texture, nullptr, &target);
        return;
    }
    target.x = 2 * pivot_.x - target.x - target.w;
    target.y = 2 * pivot_.y - target.y - target.h;
    SDL_RenderCopyExF(renderer_, texture, nullptr, &target, 180, nullptr, SDL_FLIP_NONE);
}

// Polygone convexe aux bords adoucis : un cœur plein, puis un liseré d'un pixel qui s'efface.
void Gfx::polygon(const std::vector<SDL_FPoint>& points, SDL_Color color) {
    const int count = static_cast<int>(points.size());
    float area = 0;
    for (int i = 0; i < count; ++i) {
        const SDL_FPoint a = points[i], b = points[(i + 1) % count];
        area += a.x * b.y - b.x * a.y;
    }
    const float turn = area < 0 ? -0.5F : 0.5F;
    std::vector<SDL_Vertex> vertices(2 * count);
    std::vector<int> indices;
    for (int i = 0; i < count; ++i) {
        const SDL_FPoint before = points[(i + count - 1) % count], at = points[i], after = points[(i + 1) % count];
        const float d0 = std::max(0.01F, std::hypot(at.x - before.x, at.y - before.y)), d1 = std::max(0.01F, std::hypot(after.x - at.x, after.y - at.y));
        const float x = (at.y - before.y) / d0 + (after.y - at.y) / d1, y = -(at.x - before.x) / d0 - (after.x - at.x) / d1;
        const float k = turn * 2 / std::max(0.5F, x * x + y * y);
        vertices[i] = {{at.x - x * k, at.y - y * k}, color, {0, 0}};
        vertices[count + i] = {{at.x + x * k, at.y + y * k}, withAlpha(color, 0), {0, 0}};
        const int next = (i + 1) % count;
        for (const int v : {i, next, count + next, i, count + next, count + i}) indices.push_back(v);
        if (i > 1) for (const int v : {0, i - 1, i}) indices.push_back(v);
    }
    SDL_RenderGeometry(renderer_, nullptr, vertices.data(), 2 * count, indices.data(), static_cast<int>(indices.size()));
}

void Gfx::triangle(SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_Color color) { polygon({a, b, c}, color); }

void Gfx::draw(const std::string& name, float x, float y, float scale, const std::vector<std::pair<SDL_Color, SDL_Color>>& swap,
               const std::string& key, Uint8 alpha) {
    const Drawing* found = drawings_.find(name);
    if (found == nullptr || scale <= 0) return;
    Sprite& sprite = sprites_[name + "|" + number(scale) + key];
    sprite.lastUsed = SDL_GetTicks();
    if (sprite.texture == nullptr) {
        SDL_Surface* surface = rasterize(*found, scale * scale_, swap);
        if (surface == nullptr) return;
        sprite.texture = SDL_CreateTextureFromSurface(renderer_, surface);
        sprite.width = surface->w / scale_;
        sprite.height = surface->h / scale_;
        SDL_FreeSurface(surface);
        if (sprite.texture == nullptr) return;
        SDL_SetTextureBlendMode(sprite.texture, SDL_BLENDMODE_BLEND);
    }
    SDL_SetTextureAlphaMod(sprite.texture, alpha);
    const SDL_FRect target{x + found->x * scale, y + found->y * scale, sprite.width, sprite.height};
    copy(sprite.texture, target);
}

void Gfx::draw(const std::string& name, float x, float y, float scale, Uint8 alpha) { draw(name, x, y, scale, {}, "", alpha); }

void Gfx::cat(const std::string& name, float x, float y, float scale, SDL_Color on) {
    const Theme& t = *theme_;
    const SDL_Color ear = same(on, t.ear) && !same(on, t.back) ? ink::Red : t.ear;
    const SDL_Color eye = same(on, t.eye) ? ink::Cream : t.eye;
    draw(name, x, y, scale, {{ink::Night, t.cat}, {rgb(0x2a1541), dark(t.cat) ? t.cat : ink::Night}, {ink::Stripe, t.stripe}, {ink::Pink, ear},
                             {ink::Amber, eye}}, std::string("c") + t.key + number(ear.r + ear.g) + number(eye.r + eye.b), 255);
}

void Gfx::sign(const std::string& name, const SDL_Rect& rect, Uint8 alpha) {
    const Drawing* found = drawings_.find(name);
    if (found == nullptr) return;
    const float scale = std::min(rect.w / found->w, rect.h / found->h);
    draw(name, rect.x + (rect.w - found->w * scale) / 2 - found->x * scale, rect.y + (rect.h - found->h * scale) / 2 - found->y * scale, scale, alpha);
}

void Gfx::tinted(const std::string& name, const SDL_Rect& rect, SDL_Color night, SDL_Color cream) {
    const Drawing* found = drawings_.find(name);
    if (found == nullptr) return;
    const float scale = std::min(rect.w / found->w, rect.h / found->h);
    draw(name, rect.x + (rect.w - found->w * scale) / 2 - found->x * scale, rect.y + (rect.h - found->h * scale) / 2 - found->y * scale, scale,
         {{ink::Night, night}, {ink::Cream, cream}}, "t" + std::to_string(night.r * 65536 + night.g * 256 + night.b) + "," + std::to_string(cream.r * 65536 + cream.g * 256 + cream.b), 255);
}

namespace {

// Rectangle vraiment encré d'une image.
SDL_Rect inked(SDL_Surface* surface) {
    int left = surface->w, right = 0, top = surface->h, bottom = 0;
    for (int row = 0; row < surface->h; ++row) {
        const auto* line = reinterpret_cast<const Uint32*>(static_cast<const Uint8*>(surface->pixels) + row * surface->pitch);
        for (int column = 0; column < surface->w; ++column) {
            if (line[column] >> 24 < 100) continue;
            left = std::min(left, column);
            right = std::max(right, column + 1);
            top = std::min(top, row);
            bottom = std::max(bottom, row + 1);
        }
    }
    return {left, top, right - left, bottom - top};
}

// Lèvre du haut et lèvre du bas, de 0 à 1 en largeur comme en hauteur.
std::pair<float, float> lips(Jaw jaw, float at, float bend) {
    const float u = at * 2 - 1, bow = 1 - u * u;
    const float bowl = std::sqrt(std::max(0.0F, 1 - std::pow(std::fabs(u), 2.6F)));
    if (jaw == Jaw::Grin) return {bend * bow, bowl};
    if (jaw == Jaw::Pout) return {1 - bowl, 1 - bend * bow};
    return {0.06F * u * u, 1 - 0.1F * u * u * u * u};
}

}  // namespace

void Gfx::mouth(const SDL_FRect& rect, Jaw jaw, SDL_Color color, float bend) {
    const float rim = std::min(10.0F, rect.h * 0.06F) / 2;
    Sprite& sprite = sprites_["bouche" + std::to_string(static_cast<int>(jaw)) + "|" + number(rect.w) + "|" + number(rect.h) + "|" + number(bend * 10)];
    sprite.lastUsed = SDL_GetTicks();
    if (sprite.texture == nullptr) {
        std::vector<Drawing::Point> top, bottom;
        for (int i = 0; i <= 90; ++i) {
            const float at = (1 - std::cos(3.1415927F * i / 90)) / 2;
            const auto [up, low] = lips(jaw, at, bend);
            top.push_back({(rim + at * rect.w) * scale_, (rim + up * rect.h) * scale_});
            bottom.push_back({(rim + at * rect.w) * scale_, (rim + low * rect.h) * scale_});
        }
        top.insert(top.end(), bottom.rbegin(), bottom.rend());
        top.push_back(top.front());
        Drawing::Outline shape{top};
        for (auto& part : stroke(shape, rim * 2 * scale_, true)) shape.push_back(std::move(part));
        const int width = static_cast<int>(std::ceil((rect.w + rim * 2) * scale_)), height = static_cast<int>(std::ceil((rect.h + rim * 2) * scale_));
        const std::vector<float> alpha = coverage(shape, width, height);
        std::vector<Uint32> pixels(alpha.size());
        for (std::size_t i = 0; i < alpha.size(); ++i) pixels[i] = 0x00FFFFFFU | static_cast<Uint32>(std::min(1.0F, alpha[i]) * 255.0F) << 24;
        sprite.texture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, width, height);
        if (sprite.texture == nullptr) return;
        SDL_UpdateTexture(sprite.texture, nullptr, pixels.data(), width * 4);
        SDL_SetTextureBlendMode(sprite.texture, SDL_BLENDMODE_BLEND);
        sprite.width = width / scale_;
        sprite.height = height / scale_;
    }
    tint(sprite.texture, color);
    const SDL_FRect target{rect.x - rim, rect.y - rim, sprite.width, sprite.height};
    copy(sprite.texture, target);
}

std::pair<float, float> Gfx::lipsAt(const SDL_FRect& mouth, Jaw jaw, float bend, float at) {
    const auto [up, low] = lips(jaw, at, bend);
    return {mouth.y + up * mouth.h, mouth.y + low * mouth.h};
}

void Gfx::tooth(const SDL_FRect& mouth, Jaw jaw, float bend, float from, float to, float margin, SDL_Color color) {
    constexpr float Rim = 7;
    const float left = mouth.x + from * mouth.w, width = (to - from) * mouth.w;
    float top = 1e6F, bottom = -1e6F;
    for (int i = 0; i <= 8; ++i) {
        const auto [up, low] = lipsAt(mouth, jaw, bend, from + (to - from) * i / 8);
        top = std::min(top, up + margin);
        bottom = std::max(bottom, low - margin);
    }
    if (bottom <= top) return;
    Sprite& sprite = sprites_["dent|" + number(mouth.w) + "|" + number(mouth.h) + "|" + number(from * 100) + "|" + number(to * 100) + "|" + number(bend * 10)];
    sprite.lastUsed = SDL_GetTicks();
    if (sprite.texture == nullptr) {
        std::vector<Drawing::Point> upper, lower;
        for (int i = 0; i <= 8; ++i) {
            const auto [up, low] = lipsAt(mouth, jaw, bend, from + (to - from) * i / 8);
            const float x = Rim * 2 + (width - Rim * 4) * i / 8;
            upper.push_back({x * scale_, (up + margin - top + Rim) * scale_});
            lower.push_back({x * scale_, (std::max(low - margin - Rim, up + margin + Rim + 1) - top) * scale_});
        }
        upper.insert(upper.end(), lower.rbegin(), lower.rend());
        upper.push_back(upper.front());
        Drawing::Outline shape{upper};
        for (auto& part : stroke(shape, Rim * 2 * scale_, true)) shape.push_back(std::move(part));
        const int w = static_cast<int>(std::ceil(width * scale_)), h = static_cast<int>(std::ceil((bottom - top) * scale_));
        const std::vector<float> alpha = coverage(shape, w, h);
        std::vector<Uint32> pixels(alpha.size());
        for (std::size_t i = 0; i < alpha.size(); ++i) pixels[i] = 0x00FFFFFFU | static_cast<Uint32>(std::min(1.0F, alpha[i]) * 255.0F) << 24;
        sprite.texture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
        if (sprite.texture == nullptr) return;
        SDL_UpdateTexture(sprite.texture, nullptr, pixels.data(), w * 4);
        SDL_SetTextureBlendMode(sprite.texture, SDL_BLENDMODE_BLEND);
        sprite.width = w / scale_;
        sprite.height = h / scale_;
    }
    tint(sprite.texture, color);
    copy(sprite.texture, {left, top, sprite.width, sprite.height});
}

// Le mot est étiré colonne par colonne entre les deux lèvres.
// Le mot est déformé une fois pour toutes, avec des bords lisses, puis gardé comme une image.
void Gfx::teeth(const std::string& word, const SDL_FRect& rect, Jaw jaw, SDL_Color color, float bend, float gum, float side) {
    if (word.empty()) return;
    Sprite& sprite = sprites_["dents" + std::to_string(static_cast<int>(jaw)) + "|" + number(rect.w) + "|" + number(rect.h) + "|" + number(bend * 10) + "|" +
                              number(gum * 100) + "|" + number(side * 100) + "|" + word];
    sprite.lastUsed = SDL_GetTicks();
    if (sprite.texture == nullptr) {
        const int natural = std::max(1, measure(word, 100, Title));
        const int size = std::clamp(static_cast<int>(std::min(rect.h * 1.2F, rect.w * 130.0F / natural)), 12, 300);
        int above = 0;
        SDL_Surface* whole = compose(word, size, Title, above);
        if (whole == nullptr) return;
        const SDL_Rect ink = inked(whole);
        const int width = static_cast<int>(std::ceil(rect.w * (1 - 2 * side) * scale_)), height = static_cast<int>(std::ceil(rect.h * scale_));
        std::vector<Uint32> pixels(static_cast<std::size_t>(std::max(0, width)) * std::max(0, height), 0x00FFFFFFU);
        const auto alpha = [&](int column, int row) {
            if (column < ink.x || row < ink.y || column >= ink.x + ink.w || row >= ink.y + ink.h) return 0.0F;
            return static_cast<float>(reinterpret_cast<const Uint32*>(static_cast<const Uint8*>(whole->pixels) + row * whole->pitch)[column] >> 24);
        };
        constexpr int Fine = 2;  // échantillons par pixel, dans chaque sens
        std::vector<float> sums(static_cast<std::size_t>(std::max(0, height)));
        for (int x = 0; x < width && ink.w > 0; ++x) {
            std::fill(sums.begin(), sums.end(), 0.0F);
            for (int i = 0; i < Fine; ++i) {
                const float at = (x + (i + 0.5F) / Fine) / width;
                const auto [up, low] = lips(jaw, side + at * (1 - 2 * side), bend);
                const float top = (up + gum) * rect.h * scale_, tall = std::max(1.0F, (low - up - 2 * gum) * rect.h * scale_);
                const float u = ink.x + at * ink.w - 0.5F, left = std::floor(u), across = u - left;
                for (int y = std::max(0, static_cast<int>(top) - 1); y < std::min(height, static_cast<int>(top + tall) + 2); ++y) {
                    for (int j = 0; j < Fine; ++j) {
                        const float v = ink.y + (y + (j + 0.5F) / Fine - top) / tall * ink.h - 0.5F, above0 = std::floor(v), down = v - above0;
                        const int column = static_cast<int>(left), row = static_cast<int>(above0);
                        sums[static_cast<std::size_t>(y)] += (alpha(column, row) * (1 - across) + alpha(column + 1, row) * across) * (1 - down) +
                                                             (alpha(column, row + 1) * (1 - across) + alpha(column + 1, row + 1) * across) * down;
                    }
                }
            }
            for (int y = 0; y < height; ++y) {
                pixels[static_cast<std::size_t>(y) * width + x] |= static_cast<Uint32>(std::min(255.0F, sums[static_cast<std::size_t>(y)] / (Fine * Fine))) << 24;
            }
        }
        SDL_FreeSurface(whole);
        if (pixels.empty()) return;
        sprite.texture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, width, height);
        if (sprite.texture == nullptr) return;
        SDL_UpdateTexture(sprite.texture, nullptr, pixels.data(), width * 4);
        SDL_SetTextureBlendMode(sprite.texture, SDL_BLENDMODE_BLEND);
        sprite.width = width / scale_;
        sprite.height = height / scale_;
    }
    tint(sprite.texture, color);
    copy(sprite.texture, {rect.x + rect.w * side, rect.y, sprite.width, sprite.height});
}

void Gfx::line(float x0, float y0, float x1, float y1, float thickness, SDL_Color color) {
    const float length = std::hypot(x1 - x0, y1 - y0);
    if (length < 0.01F) return;
    const float nx = -(y1 - y0) / length * thickness / 2, ny = (x1 - x0) / length * thickness / 2;
    polygon({{x0 + nx, y0 + ny}, {x1 + nx, y1 + ny}, {x1 - nx, y1 - ny}, {x0 - nx, y0 - ny}}, color);
}

void Gfx::arrow(float x0, float y0, float x1, float y1, float thickness, SDL_Color color) {
    const float length = std::hypot(x1 - x0, y1 - y0);
    if (length < 0.01F) return;
    const float ux = (x1 - x0) / length, uy = (y1 - y0) / length, head = thickness * 2.1F;
    const float bx = x1 - ux * head, by = y1 - uy * head;
    line(x0 + ux * thickness, y0 + uy * thickness, bx + ux, by + uy, thickness, color);
    const float w = thickness * 1.5F;
    polygon({{x1, y1}, {bx - uy * w, by + ux * w}, {bx + uy * w, by - ux * w}}, color);
}

void Gfx::updateScale() {
    int width = ScreenWidth, height = ScreenHeight;
    SDL_GetRendererOutputSize(renderer_, &width, &height);
    const float scale = std::clamp(
        std::min(width / static_cast<float>(ScreenWidth), height / static_cast<float>(ScreenHeight)),
        0.5F, 3.0F);
    if (std::fabs(scale - scale_) < 0.01F) return;
    // Mode portable <-> dock : les polices sont régénérées à la bonne définition.
    scale_ = scale;
    clearLabels();
    clearFonts();
    clearSprites();
}

void Gfx::clearLabels() {
    for (auto& [key, value] : labels_) {
        if (value.texture != nullptr) SDL_DestroyTexture(value.texture);
    }
    labels_.clear();
}

void Gfx::begin() {
    updateScale();
    const SDL_Color color = theme_->back;
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, 255);
    SDL_RenderClear(renderer_);
}

void Gfx::present() {
    SDL_RenderPresent(renderer_);
    const Uint32 now = SDL_GetTicks();
    if (sprites_.size() > 140) {
        for (auto it = sprites_.begin(); it != sprites_.end();) {
            if (now - it->second.lastUsed <= 2000) {
                ++it;
                continue;
            }
            if (it->second.texture != nullptr) SDL_DestroyTexture(it->second.texture);
            it = sprites_.erase(it);
        }
    }
    if (labels_.size() < 500) return;
    for (auto it = labels_.begin(); it != labels_.end();) {
        if (now - it->second.lastUsed > 2000) {
            if (it->second.texture != nullptr) SDL_DestroyTexture(it->second.texture);
            it = labels_.erase(it);
        } else {
            ++it;
        }
    }
}

bool Gfx::screenshot(const std::string& path) {
    int width = 0, height = 0;
    SDL_GetRendererOutputSize(renderer_, &width, &height);
    SDL_Surface* surface =
        SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface == nullptr) return false;
    const bool ok = SDL_RenderReadPixels(renderer_, nullptr, SDL_PIXELFORMAT_ARGB8888,
                                         surface->pixels, surface->pitch) == 0 &&
                    IMG_SavePNG(surface, path.c_str()) == 0;
    SDL_FreeSurface(surface);
    return ok;
}

void Gfx::fill(const SDL_Rect& rect, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, color.a);
    SDL_RenderFillRect(renderer_, &rect);
}

void Gfx::round(const SDL_Rect& rect, int radius, SDL_Color color) {
    if (audit != nullptr) audit->push_back({rect, {}});
    const int r = std::min({radius, rect.w / 2, rect.h / 2});
    if (r <= 0) return fill(rect, color);
    fill({rect.x + r, rect.y, rect.w - 2 * r, rect.h}, color);
    fill({rect.x, rect.y + r, r, rect.h - 2 * r}, color);
    fill({rect.x + rect.w - r, rect.y + r, r, rect.h - 2 * r}, color);
    tint(disc_, color);
    const int half = DiscSize / 2;
    for (int corner = 0; corner < 4; ++corner) {
        const bool right = (corner & 1) != 0, low = (corner & 2) != 0;
        const SDL_Rect source{right ? half : 0, low ? half : 0, half, half};
        const SDL_Rect target{right ? rect.x + rect.w - r : rect.x,
                              low ? rect.y + rect.h - r : rect.y, r, r};
        SDL_RenderCopy(renderer_, disc_, &source, &target);
    }
}

void Gfx::circle(int x, int y, int radius, SDL_Color color) {
    tint(disc_, color);
    const SDL_Rect target{x - radius, y - radius, 2 * radius, 2 * radius};
    SDL_RenderCopy(renderer_, disc_, nullptr, &target);
}

void Gfx::clip(const SDL_Rect* rect) { SDL_RenderSetClipRect(renderer_, rect); }

Gfx::Clipped::Clipped(Gfx& target, const SDL_Rect& rect) : gfx(target), was(SDL_RenderIsClipEnabled(target.renderer_) == SDL_TRUE) {
    SDL_RenderGetClipRect(gfx.renderer_, &before);
    SDL_Rect inside = rect;
    if (was && !SDL_IntersectRect(&before, &rect, &inside)) inside = {rect.x, rect.y, 0, 0};
    gfx.clip(&inside);
}

Gfx::Clipped::~Clipped() { gfx.clip(was ? &before : nullptr); }

// Polices de la console pour le russe, le japonais, le chinois et le coréen.
void Gfx::findSystemFonts() {
#ifdef PAWS_SWITCH
    if (R_FAILED(plInitialize(PlServiceType_User))) return;
    for (const PlSharedFontType type : {PlSharedFontType_Standard, PlSharedFontType_ChineseSimplified, PlSharedFontType_ExtChineseSimplified,
                                        PlSharedFontType_ChineseTraditional, PlSharedFontType_KO}) {
        PlFontData found{};
        if (R_SUCCEEDED(plGetSharedFontByType(&found, type))) systemFonts_.push_back({found.address, found.size, {}, static_cast<int>(type)});
    }
#else
    const char* chosen = SDL_getenv("PAWS_POLICE");
    for (const char* path : {chosen != nullptr ? chosen : "", "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
                             "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"}) {
        if (std::ifstream(path).good()) systemFonts_.push_back({nullptr, 0, path, 0});
    }
#endif
}

// Un même caractère chinois se dessine autrement selon la langue : celle choisie passe en premier.
void Gfx::languageChanged() {
#ifdef PAWS_SWITCH
    const std::string code = language().code;
    const int first = code == "zh-Hans" ? PlSharedFontType_ChineseSimplified : code == "zh-Hant" ? PlSharedFontType_ChineseTraditional
        : code == "ko" ? PlSharedFontType_KO : PlSharedFontType_Standard;
    std::stable_sort(systemFonts_.begin(), systemFonts_.end(), [first](const Source& a, const Source& b) {
        return std::pair(a.kind != first, a.kind) < std::pair(b.kind != first, b.kind);
    });
#endif
    clearLabels();
    clearFonts();
}

void Gfx::clearFonts() {
    for (auto& [key, value] : fonts_) if (value != nullptr) TTF_CloseFont(value);
    fonts_.clear();
    widths_.clear();
    caps_.clear();
}

TTF_Font* Gfx::font(int size, int face, int source) {
    if (face == Bold && size >= 26) face = Title;
    const auto [place, added] = fonts_.try_emplace({size, face, source}, nullptr);
    if (!added) return place->second;
    const int pixels = std::max(6, static_cast<int>(std::lround(size * scale_ * (source == 0 ? 1.0F : 0.9F))));
    if (source > 0) {
        const Source& system = systemFonts_[source - 1];
        place->second = system.data == nullptr ? TTF_OpenFont(system.path.c_str(), pixels)
            : TTF_OpenFontRW(SDL_RWFromConstMem(system.data, static_cast<int>(system.size)), 1, pixels);
        // Le gras simulé épaissit les lettres sans les écarter : illisible en cyrillique.
        if (place->second != nullptr && face != Plain && std::strcmp(language().code, "ru") != 0) TTF_SetFontStyle(place->second, TTF_STYLE_BOLD);
        return place->second;
    }
    const char* const files[] = {"Onest-SemiBold", "Onest-Bold", "AlumniSans-Black"};
    place->second = TTF_OpenFont((assets_ + "/fonts/" + files[face] + ".ttf").c_str(), pixels);
    return place->second;
}

namespace {

std::vector<std::pair<std::string, Uint32>> characters(const std::string& text) {
    std::vector<std::pair<std::string, Uint32>> result;
    for (std::size_t i = 0; i < text.size();) {
        const unsigned char lead = text[i];
        const std::size_t length = std::min<std::size_t>(lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4, text.size() - i);
        Uint32 code = length == 1 ? lead : lead & (0xFF >> (length + 1));
        for (std::size_t k = 1; k < length; ++k) code = code << 6 | (text[i + k] & 0x3F);
        result.emplace_back(text.substr(i, length), code);
        i += length;
    }
    return result;
}

// Japonais et chinois : une ligne peut se couper entre deux caractères, sauf avant une ponctuation.
bool ideograph(Uint32 code) { return (code >= 0x2E80 && code <= 0x9FFF) || (code >= 0xF900 && code <= 0xFAFF) || (code >= 0xFF00 && code <= 0xFFEF); }
bool staysBehind(const std::string& character) {
    static const std::string list = "、。，．！？：；）」』】》〉ー…・ぁぃぅぇぉっゃゅょァィゥェォッャュョ”’%),.!?:;";
    return list.find(character) != std::string::npos;
}
bool staysAhead(const std::string& character) {
    static const std::string list = "（「『【《〈“‘(";
    return list.find(character) != std::string::npos;
}

}  // namespace

// Découpe un texte par police : une seule pour tout le texte si possible, sinon caractère par caractère.
std::vector<std::pair<TTF_Font*, std::string>> Gfx::runs(const std::string& value, int size, int face) {
    const int count = static_cast<int>(systemFonts_.size()) + 1;
    TTF_Font* const own = font(size, face);
    if (own == nullptr) return {};
    if (std::all_of(value.begin(), value.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; })) return {{own, value}};
    const auto letters = characters(value);
    for (int source = 0; source < count; ++source) {
        TTF_Font* found = font(size, face, source);
        if (found != nullptr && std::all_of(letters.begin(), letters.end(), [found](const auto& letter) { return TTF_GlyphIsProvided32(found, letter.second) != 0; })) return {{found, value}};
    }
    std::vector<std::pair<TTF_Font*, std::string>> result;
    for (const auto& [text, code] : letters) {
        TTF_Font* chosen = own;
        for (int source = 0; source < count; ++source) {
            TTF_Font* found = font(size, face, source);
            if (found == nullptr || TTF_GlyphIsProvided32(found, code) == 0) continue;
            chosen = found;
            break;
        }
        if (result.empty() || result.back().first != chosen) result.emplace_back(chosen, text);
        else result.back().second += text;
    }
    return result;
}

// Le texte sur une seule image, quelle que soit la police de chaque caractère ; above : hauteur au-dessus de la ligne de base.
SDL_Surface* Gfx::compose(const std::string& value, int size, int face, int& above) {
    std::vector<std::pair<SDL_Surface*, int>> parts;  // et leur ligne de base
    int width = 0, below = 0;
    above = 0;
    for (const auto& [source, text] : runs(value, size, face)) {
        SDL_Surface* surface = TTF_RenderUTF8_Blended(source, text.c_str(), {255, 255, 255, 255});
        if (surface == nullptr) continue;
        const int ascent = TTF_FontAscent(source);
        parts.emplace_back(surface, ascent);
        width += surface->w;
        above = std::max(above, ascent);
        below = std::max(below, surface->h - ascent);
    }
    if (parts.empty()) return nullptr;
    if (parts.size() == 1) return parts.front().first;
    SDL_Surface* whole = SDL_CreateRGBSurfaceWithFormat(0, width, above + below, 32, SDL_PIXELFORMAT_ARGB8888);
    int x = 0;
    for (const auto& [surface, ascent] : parts) {
        SDL_Rect target{x, above - ascent, surface->w, surface->h};
        SDL_SetSurfaceBlendMode(surface, SDL_BLENDMODE_NONE);
        if (whole != nullptr) SDL_BlitSurface(surface, nullptr, whole, &target);
        x += surface->w;
        SDL_FreeSurface(surface);
    }
    return whole;
}

const Gfx::Label& Gfx::label(const std::string& value, int size, int face) {
    Label& entry = labels_[std::to_string(size) + "rbt"[face] + value];
    entry.lastUsed = SDL_GetTicks();
    if (entry.texture != nullptr || value.empty()) return entry;
    int above = 0;
    SDL_Surface* whole = compose(value, size, face, above);
    if (whole == nullptr) return entry;
    entry.texture = SDL_CreateTextureFromSurface(renderer_, whole);
    entry.width = static_cast<int>(std::lround(whole->w / scale_));
    entry.height = static_cast<int>(std::lround(whole->h / scale_));
    // Même ligne de base quelle que soit la police.
    entry.top = static_cast<int>(std::lround((TTF_FontAscent(font(size, face)) - above) / scale_));
    if (value.size() <= 4) {
        const SDL_Rect ink = inked(whole);
        entry.middleX = (ink.x + ink.w / 2.0F) / scale_;
        entry.middleY = (ink.y + ink.h / 2.0F) / scale_;
    }
    SDL_FreeSurface(whole);
    return entry;
}

int Gfx::capMiddle(int size, int face) {
    const auto [place, added] = caps_.try_emplace({size, face}, 0);
    TTF_Font* own = font(size, face);
    if (!added || own == nullptr) return place->second;
    int top = 0;
    TTF_GlyphMetrics(own, 'H', nullptr, nullptr, nullptr, &top, nullptr);
    return place->second = static_cast<int>(std::lround((TTF_FontAscent(own) - top / 2.0F) / scale_));
}

int Gfx::measure(const std::string& value, int size, int face) {
    if (widths_.size() > 6000) widths_.clear();
    const auto [place, added] = widths_.try_emplace(std::to_string(size) + "rbt"[face] + value, 0);
    if (!added) return place->second;
    int total = 0;
    for (const auto& [source, text] : runs(value, size, face)) {
        int width = 0;
        if (TTF_SizeUTF8(source, text.c_str(), &width, nullptr) == 0) total += width;
    }
    return place->second = static_cast<int>(std::lround(total / scale_));
}

int Gfx::textWidth(const std::string& value, int size, int face) { return measure(tr(value), size, face); }

int Gfx::text(const std::string& value, int x, int y, int size, SDL_Color color, Align align, int face, int maxWidth) {
    return write(tr(value), x, y, size, color, align, face, maxWidth);
}

void Gfx::glyph(const std::string& value, float x, float y, int size, SDL_Color color, int face) {
    const Label& entry = label(value, size, face);
    if (entry.texture == nullptr) return;
    tint(entry.texture, color);
    const SDL_FRect target{x - entry.middleX, y - entry.middleY, static_cast<float>(entry.width), static_cast<float>(entry.height)};
    SDL_RenderCopyF(renderer_, entry.texture, nullptr, &target);
}

int Gfx::middle(const std::string& value, int x, int y, int size, SDL_Color color, Align align, int face, int maxWidth) {
    return write(tr(value), x, y - capMiddle(size, face), size, color, align, face, maxWidth);
}

int Gfx::write(const std::string& value, int x, int y, int size, SDL_Color color, Align align,
               int face, int maxWidth) {
    if (value.empty()) return 0;
    std::string shown = value;
    // Trop long : on réduit un peu, puis on coupe.
    if (maxWidth > 0) {
        const int wanted = size, smallest = std::min(size, std::max(13, size * (size > 30 ? 5 : 7) / 10));
        while (size > smallest && measure(shown, size, face) > maxWidth) --size;
        y += capMiddle(wanted, face) - capMiddle(size, face);
    }
    if (maxWidth > 0 && measure(shown, size, face) > maxWidth) {
        while (!shown.empty() && measure(shown + "...", size, face) > maxWidth) {
            while (!shown.empty() && (static_cast<unsigned char>(shown.back()) & 0xC0) == 0x80) shown.pop_back();
            if (!shown.empty()) shown.pop_back();
        }
        while (!shown.empty() && shown.back() == ' ') shown.pop_back();
        shown += "...";
    }
    const Label& entry = label(shown, size, face);
    if (entry.texture == nullptr) return 0;
    if (align == Align::Center) x -= entry.width / 2;
    if (align == Align::Right) x -= entry.width;
    tint(entry.texture, color);
    const SDL_Rect target{x, y + entry.top, entry.width, entry.height};
    SDL_RenderCopy(renderer_, entry.texture, nullptr, &target);
    // Un texte coupé exprès par une liste qui défile n'est pas un défaut.
    if (audit != nullptr && SDL_RenderIsClipEnabled(renderer_) == SDL_FALSE) audit->push_back({{x, y, entry.width, size * 5 / 4}, shown, shown != value});
    return entry.width;
}

std::vector<std::string> Gfx::wrap(const std::string& value, int width, int size, int face) {
    // Morceaux insécables, avec l'espace qui les précède.
    std::vector<std::pair<std::string, bool>> pieces;
    bool space = false, glued = false, previous = false;
    for (const auto& [text, code] : characters(value)) {
        if (code == ' ') {
            space = true;
            continue;
        }
        const bool wide = ideograph(code);
        const bool breaks = pieces.empty() || space || ((wide || previous) && !glued && !staysBehind(text));
        if (breaks) pieces.emplace_back(text, space);
        else pieces.back().first += text;
        space = false;
        glued = staysAhead(text);
        previous = wide;
    }
    std::vector<std::string> lines;
    std::string line;
    for (const auto& [text, spaced] : pieces) {
        const std::string longer = line.empty() ? text : line + (spaced ? " " : "") + text;
        if (!line.empty() && measure(longer, size, face) > width) {
            lines.push_back(line);
            line = text;
        } else {
            line = longer;
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

int Gfx::paragraphHeight(const std::string& value, int width, int size) {
    return static_cast<int>(wrap(tr(value), width, size).size()) * (size + size / 3);
}

int Gfx::paragraph(const std::string& value, int x, int y, int width, int size, SDL_Color color, int maxHeight, Align align, int face) {
    const std::string shown = tr(value);
    const auto step = [&] { return face == Title ? size * 9 / 10 : size + size / 3; };
    std::vector<std::string> lines = wrap(shown, width, size, face);
    const auto tooBig = [&] {
        return static_cast<int>(lines.size()) * step() > maxHeight ||
               std::any_of(lines.begin(), lines.end(), [&](const std::string& line) { return measure(line, size, face) > width; });
    };
    while (maxHeight > 0 && size > 13 && tooBig()) lines = wrap(shown, width, --size, face);
    int height = 0;
    for (const std::string& line : lines) {
        write(line, align == Align::Center ? x + width / 2 : align == Align::Right ? x + width : x, y + height, size, color, align, face, 0);
        height += step();
        // Pour les tests : cette ligne sort de la place prévue.
        if (audit != nullptr && !audit->empty() && maxHeight > 0 && height > maxHeight + 6) audit->back().cut = true;
    }
    return height;
}

void Gfx::piece(chess::Piece piece, const SDL_Rect& rect, Uint8 alpha, bool scared) {
    if (piece.type == chess::PieceType::Empty) return;
    const int type = static_cast<int>(piece.type) - 1;
    const bool white = piece.color == chess::Color::White;
    if (cats_) {
        const char* const letters = "pnbrqk";
        const std::string name = std::string("piece/") + (white ? 'w' : 'b') + letters[type] + (scared && type == 5 ? "-peur" : "");
        return draw(name, static_cast<float>(rect.x), static_cast<float>(rect.y), rect.w / 1000.0F, alpha);
    }
    SDL_Texture* texture = pieces_[white ? 0 : 1][type];
    SDL_SetTextureAlphaMod(texture, alpha);
    SDL_RenderCopy(renderer_, texture, nullptr, &rect);
}

void Gfx::squares(const SDL_Rect& rect, SDL_Color light, SDL_Color dark) {
    const int size = rect.w / 8;
    fill(rect, light);
    for (int i = 0; i < 64; ++i) {
        if ((i / 8 + i % 8) % 2 == 1) fill({rect.x + i % 8 * size, rect.y + i / 8 * size, size, size}, dark);
    }
}

void Gfx::board(const SDL_Rect& rect) {
    if (board_ != nullptr) SDL_RenderCopy(renderer_, board_, nullptr, &rect);
    else squares(rect, lightSquare(), darkSquare());
}

void Gfx::board(const SDL_Rect& rect, const BoardStyle& style) {
    if (style.textured) image(std::string("boards/") + style.key, rect);
    else if (&style == &boardStyles().front()) squares(rect, theme_->light, theme_->dark);
    else squares(rect, style.light, style.dark);
}
