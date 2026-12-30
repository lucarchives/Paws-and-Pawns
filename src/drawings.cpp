#include "drawings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace {

using Point = Drawing::Point;
using Outline = Drawing::Outline;

SDL_Color colorOf(const std::string& hex) {
    const unsigned long value = std::strtoul(hex.c_str(), nullptr, 16);
    return {static_cast<Uint8>(value >> 16), static_cast<Uint8>(value >> 8), static_cast<Uint8>(value), 255};
}

Outline parse(const char* at, std::vector<std::vector<int>>* knots = nullptr) {
    Outline result;
    const auto number = [&at] {
        char* end = nullptr;
        const float value = std::strtof(at, &end);
        at = end;
        return value;
    };
    while (*at != '\0') {
        const char command = *at++;
        if (command == 'Z') {
            if (!result.empty() && !result.back().empty()) result.back().push_back(result.back().front());
        } else if (command == 'M') {
            const float x = number(), y = number();
            result.push_back({{x, y}});
        } else if (command == 'L' && !result.empty()) {
            const float x = number(), y = number();
            result.back().push_back({x, y});
        } else if (command == 'C' && !result.empty()) {
            const Point a = result.back().back();
            float v[6];
            for (float& value : v) value = number();
            const float size = std::hypot(v[0] - a.x, v[1] - a.y) + std::hypot(v[2] - v[0], v[3] - v[1]) + std::hypot(v[4] - v[2], v[5] - v[3]);
            const int steps = std::clamp(static_cast<int>(std::sqrt(size) * 1.6F), 6, 28);
            for (int i = 1; i <= steps; ++i) {
                const float t = static_cast<float>(i) / steps, u = 1 - t;
                const float b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
                result.back().push_back({b0 * a.x + b1 * v[0] + b2 * v[2] + b3 * v[4], b0 * a.y + b1 * v[1] + b2 * v[3] + b3 * v[5]});
            }
        }
        if (knots == nullptr || result.empty() || (command != 'M' && command != 'L' && command != 'C' && command != 'Z')) continue;
        if (command == 'M') knots->emplace_back();
        else knots->back().push_back(static_cast<int>(result.back().size()) - 1);
    }
    return result;
}

}  // namespace

// Un trait devient une suite de rectangles et de disques tournant tous dans le même sens.
Outline stroke(const Outline& source, float width, bool round) {
    Outline result;
    const float r = width / 2;
    const auto disc = [&](Point c) {
        std::vector<Point> shape;
        const int sides = std::clamp(static_cast<int>(r * 3), 12, 40);
        for (int i = 0; i <= sides; ++i) shape.push_back({c.x + r * std::cos(6.2831853F * i / sides), c.y + r * std::sin(6.2831853F * i / sides)});
        result.push_back(std::move(shape));
    };
    for (const auto& path : source) {
        if (path.size() < 2) continue;
        const bool closed = std::hypot(path.front().x - path.back().x, path.front().y - path.back().y) < 0.01F;
        for (std::size_t i = 0; i + 1 < path.size(); ++i) {
            const Point a = path[i], b = path[i + 1];
            const float length = std::hypot(b.x - a.x, b.y - a.y);
            if (length < 0.001F) continue;
            const float nx = -(b.y - a.y) / length * r, ny = (b.x - a.x) / length * r;
            result.push_back({{a.x - nx, a.y - ny}, {b.x - nx, b.y - ny}, {b.x + nx, b.y + ny}, {a.x + nx, a.y + ny}, {a.x - nx, a.y - ny}});
            if (i > 0 || closed || round) disc(a);
        }
        if (round && !closed) disc(path.back());
    }
    return result;
}

namespace {

Outline moved(Outline outline, float dx, float dy, float scale) {
    for (auto& path : outline) {
        for (Point& point : path) point = {(point.x + dx) * scale, (point.y + dy) * scale};
    }
    return outline;
}

}  // namespace

// Aires signées cumulées le long de chaque ligne : exact sur les bords, sans suréchantillonnage.
std::vector<float> coverage(const Outline& outline, int width, int height, bool holes) {
    std::vector<float> cells(static_cast<std::size_t>(width + 2) * height, 0.0F);
    const int stride = width + 2;
    const auto edge = [&](Point a, Point b) {
        if (a.y == b.y) return;
        const float sign = a.y < b.y ? 1.0F : -1.0F;
        if (a.y > b.y) std::swap(a, b);
        const float slope = (b.x - a.x) / (b.y - a.y);
        const int last = std::min(height - 1, static_cast<int>(std::ceil(b.y)) - 1);
        for (int row = std::max(0, static_cast<int>(std::floor(a.y))); row <= last; ++row) {
            const float y0 = std::max(a.y, static_cast<float>(row)), y1 = std::min(b.y, row + 1.0F);
            if (y1 <= y0) continue;
            float x0 = std::clamp(a.x + (y0 - a.y) * slope, 0.0F, static_cast<float>(width));
            float x1 = std::clamp(a.x + (y1 - a.y) * slope, 0.0F, static_cast<float>(width));
            if (x0 > x1) std::swap(x0, x1);
            const float area = (y1 - y0) * sign;
            float* line = &cells[static_cast<std::size_t>(row) * stride];
            const int from = static_cast<int>(x0), to = static_cast<int>(x1);
            if (from == to) {
                const float middle = (x0 + x1) / 2 - from;
                line[from] += area * (1 - middle);
                line[from + 1] += area * middle;
                continue;
            }
            const float perPixel = area / (x1 - x0);
            float before = 0;  // part déjà couverte à droite du bord
            for (int x = from; x <= to; ++x) {
                const float l = std::max(x0, static_cast<float>(x)), r = std::min(x1, x + 1.0F);
                const float part = perPixel * (r - l);
                const float covered = part * (1 - ((l + r) / 2 - x));
                line[x] += covered + before;
                before = part - covered;
            }
            line[to + 1] += before;
        }
    };
    for (const auto& path : outline) {
        if (path.size() < 3) continue;
        for (std::size_t i = 0; i + 1 < path.size(); ++i) edge(path[i], path[i + 1]);
        edge(path.back(), path.front());
    }
    std::vector<float> result(static_cast<std::size_t>(width) * height);
    for (int y = 0; y < height; ++y) {
        float sum = 0;
        for (int x = 0; x < width; ++x) {
            sum += cells[static_cast<std::size_t>(y) * stride + x];
            float value = std::fabs(sum);
            if (holes) {
                value = std::fmod(value, 2.0F);
                if (value > 1) value = 2 - value;
            }
            result[static_cast<std::size_t>(y) * width + x] = value > 0.998F ? 1.0F : value < 0.002F ? 0.0F : value;
        }
    }
    return result;
}

bool Drawings::load(const std::string& path, std::string& error) {
    std::ifstream input(path);
    std::string line;
    Drawing* current = nullptr;
    while (std::getline(input, line)) {
        if (line.empty()) continue;
        std::istringstream words(line.substr(1));
        if (line[0] == '#') {
            std::string name;
            float x1 = 0, y1 = 0;
            words >> name;
            current = &list_[name];
            words >> current->x >> current->y >> x1 >> y1;
            current->w = x1 - current->x;
            current->h = y1 - current->y;
            std::getline(words >> std::ws, current->rest);
            continue;
        }
        if (current == nullptr) continue;
        Drawing::Layer layer;
        layer.kind = line[0];
        if (line[0] == 'F' || line[0] == 'S') {
            std::string color, outline;
            float opacity = 1;
            int round = 0;
            words >> color >> opacity;
            if (line[0] == 'S') words >> layer.width >> round;
            std::getline(words >> std::ws, outline);
            layer.color = colorOf(color);
            layer.color.a = static_cast<Uint8>(std::lround(opacity * 255));
            layer.round = round != 0;
            layer.outline = parse(outline.c_str(), &layer.knots);
        } else {
            std::string part;
            while (std::getline(words >> std::ws, part, '|')) {
                Outline shape = parse(part.c_str() + 1);
                // Les formes réunies tournent toutes dans le même sens.
                if (part[0] == '-') for (auto& contour : shape) std::reverse(contour.begin(), contour.end());
                layer.outline.insert(layer.outline.end(), shape.begin(), shape.end());
            }
        }
        current->layers.push_back(std::move(layer));
    }
    if (list_.empty()) error = "Dessins introuvables : " + path;
    return !list_.empty();
}

const Drawing* Drawings::find(const std::string& name) const {
    const auto found = list_.find(name);
    return found == list_.end() ? nullptr : &found->second;
}

SDL_Surface* rasterize(const Drawing& drawing, float scale, const std::vector<std::pair<SDL_Color, SDL_Color>>& swap) {
    const int width = std::max(1, static_cast<int>(std::ceil(drawing.w * scale))), height = std::max(1, static_cast<int>(std::ceil(drawing.h * scale)));
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface == nullptr) return nullptr;
    SDL_FillRect(surface, nullptr, 0);
    struct Mask {
        SDL_Rect area{};
        std::vector<float> alpha;
        float at(int x, int y) const {
            const int column = x - area.x, row = y - area.y;
            if (column < 0 || row < 0 || column >= area.w || row >= area.h) return 0;
            return alpha[static_cast<std::size_t>(row) * area.w + column];
        }
    };
    // Seul le rectangle qui contient la forme est calculé.
    const auto cover = [&](Outline shape, bool holes) {
        float left = 1e9F, top = 1e9F, right = -1e9F, bottom = -1e9F;
        for (const auto& path : shape) {
            for (const Point& point : path) {
                left = std::min(left, point.x);
                right = std::max(right, point.x);
                top = std::min(top, point.y);
                bottom = std::max(bottom, point.y);
            }
        }
        Mask mask;
        const int x0 = std::clamp(static_cast<int>(std::floor(left)), 0, width), x1 = std::clamp(static_cast<int>(std::ceil(right)), 0, width);
        const int y0 = std::clamp(static_cast<int>(std::floor(top)), 0, height), y1 = std::clamp(static_cast<int>(std::ceil(bottom)), 0, height);
        if (x1 <= x0 || y1 <= y0) return mask;
        mask.area = {x0, y0, x1 - x0, y1 - y0};
        mask.alpha = coverage(moved(std::move(shape), static_cast<float>(-x0), static_cast<float>(-y0), 1), mask.area.w, mask.area.h, holes);
        return mask;
    };
    // Ce qui est découpé se compose à part, puis se pose d'un coup : pas de liseré entre deux formes au même bord.
    bool clipped = false;
    Mask clip;
    std::vector<Uint32> group;
    const auto blend = [](Uint32& below, SDL_Color color, float a) {
        if (a <= 0) return;
        const Uint32 plain = static_cast<Uint32>(color.r) << 16 | static_cast<Uint32>(color.g) << 8 | color.b;
        if (a >= 1 || below == 0) {  // presque tous les points : plein, ou sur du vide
            below = static_cast<Uint32>(std::lround(std::min(a, 1.0F) * 255)) << 24 | plain;
            return;
        }
        const float under = (below >> 24) / 255.0F, whole = a + under * (1 - a);
        const auto channel = [&](int shift, Uint8 value) {
            const float old = static_cast<float>((below >> shift) & 255);
            return static_cast<Uint32>(std::lround((value * a + old * under * (1 - a)) / whole)) << shift;
        };
        below = static_cast<Uint32>(std::lround(whole * 255)) << 24 | channel(16, color.r) | channel(8, color.g) | channel(0, color.b);
    };
    const auto pixel = [&](int x, int y) -> Uint32& {
        return reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) + y * surface->pitch)[x];
    };
    const auto settle = [&] {
        if (!group.empty()) {
            for (int y = 0; y < clip.area.h; ++y) {
                for (int x = 0; x < clip.area.w; ++x) {
                    const std::size_t at = static_cast<std::size_t>(y) * clip.area.w + x;
                    const Uint32 value = group[at];
                    const SDL_Color color{static_cast<Uint8>(value >> 16), static_cast<Uint8>(value >> 8), static_cast<Uint8>(value), 255};
                    blend(pixel(x + clip.area.x, y + clip.area.y), color, (value >> 24) / 255.0F * std::min(1.0F, clip.alpha[at]));
                }
            }
        }
        group.clear();
    };
    for (const Drawing::Layer& layer : drawing.layers) {
        if (layer.kind == 'C' && layer.outline.empty()) {
            settle();
            clipped = false;
            continue;
        }
        // Le contour se trace à sa taille finale : ses ronds n'ont que les côtés qu'on peut voir.
        Outline placed = moved(layer.outline, -drawing.x, -drawing.y, scale);
        const Mask shape = cover(layer.kind == 'S' ? stroke(placed, layer.width * scale, layer.round) : std::move(placed), layer.kind == 'E');
        if (layer.kind == 'C' || layer.kind == 'E') {
            settle();
            if (clipped) {
                for (int y = 0; y < clip.area.h; ++y) {
                    for (int x = 0; x < clip.area.w; ++x) clip.alpha[static_cast<std::size_t>(y) * clip.area.w + x] *= shape.at(x + clip.area.x, y + clip.area.y);
                }
            } else {
                clip = shape;
            }
            clipped = true;
            continue;
        }
        SDL_Color color = layer.color;
        for (const auto& [from, to] : swap) {
            if (from.r == color.r && from.g == color.g && from.b == color.b) {
                color = {to.r, to.g, to.b, color.a};
                break;
            }
        }
        if (clipped && group.empty()) group.assign(clip.alpha.size(), 0);
        for (int y = shape.area.y; y < shape.area.y + shape.area.h; ++y) {
            for (int x = shape.area.x; x < shape.area.x + shape.area.w; ++x) {
                const float a = std::min(1.0F, shape.at(x, y)) * (color.a / 255.0F);
                if (!clipped) {
                    blend(pixel(x, y), color, a);
                    continue;
                }
                const int column = x - clip.area.x, row = y - clip.area.y;
                if (column >= 0 && row >= 0 && column < clip.area.w && row < clip.area.h) blend(group[static_cast<std::size_t>(row) * clip.area.w + column], color, a);
            }
        }
    }
    settle();
    return surface;
}
