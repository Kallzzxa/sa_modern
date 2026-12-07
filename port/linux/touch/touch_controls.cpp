// SPDX-License-Identifier: GPL-3.0-or-later
#include "touch_controls.h"

#include <math.h>
#include <string.h>

namespace touch {
namespace {

// x from the left edge (or, negative, from the right), y and radius: all in screen heights. The labels are what PC's
// default pad bindings do with each button (ControllerConfig.cpp, InitDefaultControlConfigJoyPad)
struct Place {
    const char *label;
    float x, y, radius;
    int button, trigger;
};
const Place places[] = {
    {"RUN", -0.20f, 0.87f, 0.085f, A, -1},        // sprint, accelerate
    {"FIRE", -0.10f, 0.70f, 0.085f, B, -1},
    {"JUMP", -0.37f, 0.87f, 0.075f, X, -1},       // jump, brake
    {"CAR", -0.27f, 0.69f, 0.070f, Y, -1},        // enter, exit
    {"AIM", -0.10f, 0.51f, 0.070f, RSHOULDER, -1},  // lock target, handbrake
    {"ALT", -0.27f, 0.52f, 0.055f, LSHOULDER, -1},  // alternate fire, answer phone
    {"W+", -0.09f, 0.35f, 0.055f, -1, RTRIGGER},  // next weapon, look right
    {"W-", -0.23f, 0.35f, 0.055f, -1, LTRIGGER},  // previous weapon, look left
    {"DUCK", 0.10f, 0.47f, 0.055f, LSTICK, -1},   // crouch, horn
    {"LOOK", 0.24f, 0.47f, 0.055f, RSTICK, -1},   // look behind, sub-mission
    {"CAM", 0.62f, 0.08f, 0.050f, BACK, -1},
    {"II", 0.76f, 0.08f, 0.050f, START, -1},
    {"^", 0.17f, 0.09f, 0.045f, UP, -1},
    {"V", 0.17f, 0.27f, 0.045f, DOWN, -1},
    {"<", 0.08f, 0.18f, 0.045f, LEFT, -1},
    {">", 0.26f, 0.18f, 0.045f, RIGHT, -1},
};

const float STICK_RADIUS = 0.14f;  // screen heights
const float DEAD_ZONE = 0.12f;     // of the radius

// 3x5 glyphs, a row per 3 bits from the top
unsigned Glyph(char c)
{
    static const struct { char c; unsigned bits; } glyphs[] = {
        {'A', 025755}, {'C', 034443}, {'D', 065556}, {'E', 074647}, {'F', 074644}, {'I', 072227}, {'J', 011152},
        {'K', 055655}, {'L', 044447}, {'M', 057755}, {'N', 065555}, {'O', 025552}, {'P', 065644}, {'R', 065655},
        {'T', 072222}, {'U', 055557}, {'V', 055552}, {'W', 055775}, {'+', 002720}, {'-', 000700}, {'^', 025000},
        {'<', 012421}, {'>', 042124},
    };
    for (const auto &g : glyphs)
        if (g.c == c)
            return g.bits;
    return 0;
}

void Disc(std::vector<Vertex> &out, float x, float y, float radius, float shade, float alpha)
{
    const int segments = 32;
    for (int i = 0; i < segments; i++) {
        float a = i * 6.2831853f / segments, b = (i + 1) * 6.2831853f / segments;
        out.push_back({x, y, shade, shade, shade, alpha});
        out.push_back({x + radius * cosf(a), y + radius * sinf(a), shade, shade, shade, alpha});
        out.push_back({x + radius * cosf(b), y + radius * sinf(b), shade, shade, shade, alpha});
    }
}

void Text(std::vector<Vertex> &out, const char *text, float x, float y, float cell)
{
    int length = (int)strlen(text);
    float left = x - (length * 4 - 1) * cell / 2, top = y - 5 * cell / 2;
    for (int i = 0; i < length; i++) {
        unsigned bits = Glyph(text[i]);
        for (int p = 0; p < 15; p++) {
            if (!(bits & (1u << (14 - p))))
                continue;
            float x0 = left + (i * 4 + p % 3) * cell, y0 = top + (p / 3) * cell;
            Vertex v[4] = {{x0, y0, 1, 1, 1, .9f}, {x0 + cell, y0, 1, 1, 1, .9f},
                           {x0 + cell, y0 + cell, 1, 1, 1, .9f}, {x0, y0 + cell, 1, 1, 1, .9f}};
            for (int k : {0, 1, 2, 0, 2, 3})
                out.push_back(v[k]);
        }
    }
}

}  // namespace

void Controls::Resize(int w, int h)
{
    width = w;
    height = h;
    widgets.clear();
    for (const Place &p : places)
        widgets.push_back({p.label, (p.x < 0 ? w + p.x * h : p.x * h), p.y * h, p.radius * h, p.button, p.trigger});
    fingers.clear();
}

void Controls::Down(long long id, float x, float y)
{
    Up(id);
    Finger f = {id, IDLE, -1, x, y, x, y};
    for (int i = 0; i < (int)widgets.size(); i++) {
        float dx = x - widgets[i].x, dy = y - widgets[i].y;
        if (dx * dx + dy * dy <= widgets[i].radius * widgets[i].radius) {
            f.role = BUTTON;
            f.widget = i;
        }
    }
    if (f.role == IDLE) {
        // elsewhere: a stick centred where the finger landed, one for each half of the screen
        f.role = x < width / 2.0f ? MOVE_STICK : LOOK_STICK;
        for (const Finger &other : fingers)
            if (other.role == f.role)
                f.role = IDLE;
    }
    fingers.push_back(f);
}

void Controls::Move(long long id, float x, float y)
{
    for (Finger &f : fingers)
        if (f.id == id) {
            f.x = x;
            f.y = y;
        }
}

void Controls::Up(long long id)
{
    for (size_t i = 0; i < fingers.size(); i++)
        if (fingers[i].id == id) {
            fingers.erase(fingers.begin() + i);
            return;
        }
}

void Controls::ReleaseAll() { fingers.clear(); }

Pad Controls::State() const
{
    Pad pad = {};
    pad.axis[LTRIGGER] = pad.axis[RTRIGGER] = -32768;
    for (const Finger &f : fingers) {
        if (f.role == BUTTON) {
            const Widget &w = widgets[f.widget];
            if (w.button >= 0)
                pad.button[w.button] = true;
            if (w.trigger >= 0)
                pad.axis[w.trigger] = 32767;
        } else if (f.role != IDLE) {
            float dx = (f.x - f.startX) / (STICK_RADIUS * height), dy = (f.y - f.startY) / (STICK_RADIUS * height);
            float length = sqrtf(dx * dx + dy * dy);
            if (length < DEAD_ZONE)
                continue;
            if (length > 1) {
                dx /= length;
                dy /= length;
            }
            int axis = f.role == MOVE_STICK ? LEFTX : RIGHTX;
            pad.axis[axis] = (short)lroundf(dx * 32767);
            pad.axis[axis + 1] = (short)lroundf(dy * 32767);
        }
    }
    return pad;
}

void Controls::Build(std::vector<Vertex> &out) const
{
    out.clear();
    Pad pad = State();
    for (const Widget &w : widgets) {
        bool held = (w.button >= 0 && pad.button[w.button]) || (w.trigger >= 0 && pad.axis[w.trigger] > 0);
        Disc(out, w.x, w.y, w.radius, held ? 0.8f : 0.0f, held ? 0.6f : 0.35f);
        Text(out, w.label, w.x, w.y, w.radius / 9);
    }
    for (const Finger &f : fingers) {
        if (f.role != MOVE_STICK && f.role != LOOK_STICK)
            continue;
        float r = STICK_RADIUS * height, dx = f.x - f.startX, dy = f.y - f.startY, length = sqrtf(dx * dx + dy * dy);
        if (length > r) {
            dx *= r / length;
            dy *= r / length;
        }
        Disc(out, f.startX, f.startY, r, 0.0f, 0.25f);
        Disc(out, f.startX + dx, f.startY + dy, r * 0.4f, 1.0f, 0.5f);
    }
}

}  // namespace touch
