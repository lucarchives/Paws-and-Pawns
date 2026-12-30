#include "motion.hpp"

#include <cmath>

namespace {
constexpr int Travel = 120;  // le trajet du curseur, en millisecondes
int whole(float value) { return static_cast<int>(std::lround(value)); }
}  // namespace

void Motion::tick(Uint32 now, bool acted) {
    step_ = std::min<Uint32>(now - now_, 34);
    now_ = now;
    acted_ = acted;
    ++frame_;
}

void Motion::clear() {
    values_.clear();
    for (Place& cursor : cursors_) cursor = {};
    frame_ += 2;
    opened_ = now_;
}

float Motion::glide(const std::string& name, float target, int ms) {
    if (still) return target;
    Value& value = values_[name];
    if (value.frame + 1 < frame_) value = {target, target, now_ - ms, frame_};
    value.frame = frame_;
    const float shown = value.from + (value.to - value.from) * ease(static_cast<float>(now_ - value.at) / ms);
    if (value.to != target) value.from = shown, value.to = target, value.at = now_;
    return shown;
}

SDL_Rect Motion::glide(const std::string& name, const SDL_Rect& target, int ms) {
    const auto side = [&](const char* suffix, int value) { return whole(glide(name + suffix, static_cast<float>(value), ms)); };
    const int x = side("x", target.x), y = side("y", target.y), right = side("r", target.x + target.w), bottom = side("b", target.y + target.h);
    return {x, y, right - x, bottom - y};
}

SDL_Rect Motion::follow(Cursor which, const SDL_Rect& target) {
    Place& cursor = cursors_[which];
    if (still || cursor.frame == frame_) return target;  // un second dans la même image reste en place
    if (cursor.frame + 1 < frame_) {
        cursor = {};
    } else if (acted_ && SDL_RectEquals(&target, &cursor.target) == SDL_FALSE) {
        cursor.x = static_cast<float>(cursor.shown.x - target.x);
        cursor.y = static_cast<float>(cursor.shown.y - target.y);
        cursor.w = static_cast<float>(cursor.shown.w - target.w);
        cursor.h = static_cast<float>(cursor.shown.h - target.h);
        cursor.at = now_;
    }
    cursor.frame = frame_;
    cursor.target = target;
    const float left = 1 - ease(static_cast<float>(now_ - cursor.at) / Travel);
    cursor.shown = {target.x + whole(cursor.x * left), target.y + whole(cursor.y * left), target.w + whole(cursor.w * left), target.h + whole(cursor.h * left)};
    return cursor.shown;
}

bool Motion::crossing(const SDL_Rect& tile, SDL_Rect& part) const {
    const Place& cursor = cursors_[Amber];
    if (still || cursor.frame + 1 < frame_ || (!acted_ && now_ - cursor.at >= static_cast<Uint32>(Travel))) return false;
    return SDL_IntersectRect(&cursor.shown, &tile, &part) == SDL_TRUE;
}

float Steady::follow(double done, double step, Uint32 now, bool still) {
    if (started_ == 0) started_ = stepped_ = last_ = std::max<Uint32>(1, now);
    const float passed = static_cast<float>(now - last_);
    last_ = now;
    if (done > done_) {
        done_ = done;
        pace_ = static_cast<double>(now - started_) / (done / step);
        stepped_ = now;
    }
    // Une fois tout fait, elle finit sa course en un quart de seconde.
    if (still) shown_ = static_cast<float>(done);
    else if (done_ >= 1) shown_ = std::min(1.0F, shown_ + std::max(passed / 260 * (1 - shown_), passed / 1400));
    else {
        const double inside = std::min(0.92, (now - stepped_) / std::max(200.0, pace_)), wanted = std::min(1.0, done_ + inside * step);
        shown_ = std::max(shown_, shown_ + static_cast<float>(wanted - shown_) * std::min(1.0F, passed / 260));
    }
    if (shown_ > 0.999F) shown_ = 1;
    return shown_;
}
