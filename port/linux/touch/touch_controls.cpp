// SPDX-License-Identifier: GPL-3.0-or-later
#include "touch_controls.h"

#include <math.h>
#include <string.h>

namespace touch {
namespace {

// x from the left edge (ALIGN_LEFT), right edge (ALIGN_RIGHT), or screen center (ALIGN_CENTER), y and radius in screen
// heights. The labels match PC's default pad bindings (ControllerConfig.cpp, InitDefaultControlConfigJoyPad).
enum Align { ALIGN_LEFT, ALIGN_RIGHT, ALIGN_CENTER };
struct Place {
    const char *label;
    float x, y, radius;
    int button, trigger;
    Align align;
};
const Place places[] = {
    {"RUN", -0.20f, 0.87f, 0.085f, A, -1, ALIGN_RIGHT},        // sprint, accelerate
    {"FIRE", -0.10f, 0.70f, 0.085f, B, -1, ALIGN_RIGHT},
    {"JUMP", -0.37f, 0.87f, 0.075f, X, -1, ALIGN_RIGHT},       // jump, brake
    {"CAR", -0.27f, 0.69f, 0.070f, Y, -1, ALIGN_RIGHT},        // enter, exit
    {"AIM", -0.10f, 0.51f, 0.070f, RSHOULDER, -1, ALIGN_RIGHT}, // lock target, handbrake
    {"ALT", -0.27f, 0.52f, 0.055f, LSHOULDER, -1, ALIGN_RIGHT}, // alternate fire, answer phone
    {"W+", -0.09f, 0.35f, 0.055f, -1, RTRIGGER, ALIGN_RIGHT},  // next weapon, look right
    {"W-", -0.23f, 0.35f, 0.055f, -1, LTRIGGER, ALIGN_RIGHT},  // previous weapon, look left
    {"DUCK", 0.10f, 0.47f, 0.055f, LSTICK, -1, ALIGN_LEFT},    // crouch, horn
    {"LOOK", 0.24f, 0.47f, 0.055f, RSTICK, -1, ALIGN_LEFT},    // look behind, sub-mission
    {"CAM", -0.07f, 0.08f, 0.048f, BACK, -1, ALIGN_CENTER},
    {"II", 0.07f, 0.08f, 0.048f, START, -1, ALIGN_CENTER},
    {"^", 0.17f, 0.09f, 0.045f, UP, -1, ALIGN_LEFT},
    {"V", 0.17f, 0.27f, 0.045f, DOWN, -1, ALIGN_LEFT},
    {"<", 0.08f, 0.18f, 0.045f, LEFT, -1, ALIGN_LEFT},
    {">", 0.26f, 0.18f, 0.045f, RIGHT, -1, ALIGN_LEFT},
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

void DiscColor(std::vector<Vertex> &out, float x, float y, float radius, float r, float g, float b, float alpha)
{
    const int segments = 32;
    for (int i = 0; i < segments; i++) {
        float a = i * 6.2831853f / segments, bAng = (i + 1) * 6.2831853f / segments;
        out.push_back({x, y, r, g, b, alpha});
        out.push_back({x + radius * cosf(a), y + radius * sinf(a), r, g, b, alpha});
        out.push_back({x + radius * cosf(bAng), y + radius * sinf(bAng), r, g, b, alpha});
    }
}

void Ring(std::vector<Vertex> &out, float x, float y, float innerR, float outerR, float r, float g, float b, float alpha)
{
    const int segments = 32;
    for (int i = 0; i < segments; i++) {
        float a = i * 6.2831853f / segments, bAng = (i + 1) * 6.2831853f / segments;
        float ca = cosf(a), sa = sinf(a), cb = cosf(bAng), sb = sinf(bAng);
        Vertex v0 = {x + innerR * ca, y + innerR * sa, r, g, b, alpha};
        Vertex v1 = {x + outerR * ca, y + outerR * sa, r, g, b, alpha};
        Vertex v2 = {x + outerR * cb, y + outerR * sb, r, g, b, alpha};
        Vertex v3 = {x + innerR * cb, y + innerR * sb, r, g, b, alpha};
        out.push_back(v0);
        out.push_back(v1);
        out.push_back(v2);
        out.push_back(v0);
        out.push_back(v2);
        out.push_back(v3);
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
    for (const Place &p : places) {
        float px = p.align == ALIGN_RIGHT    ? w + p.x * h
                   : p.align == ALIGN_CENTER ? w * 0.5f + p.x * h
                                             : p.x * h;
        widgets.push_back({p.label, px, p.y * h, p.radius * h, p.button, p.trigger});
    }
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
        if (held) {
            DiscColor(out, w.x, w.y, w.radius, 0.25f, 0.60f, 0.90f, 0.55f);
            Ring(out, w.x, w.y, w.radius * 0.90f, w.radius, 1.0f, 1.0f, 1.0f, 0.90f);
        } else {
            DiscColor(out, w.x, w.y, w.radius, 0.05f, 0.05f, 0.08f, 0.35f);
            Ring(out, w.x, w.y, w.radius * 0.92f, w.radius, 1.0f, 1.0f, 1.0f, 0.42f);
        }
        Text(out, w.label, w.x, w.y, w.radius / 9);
    }
    bool hasMoveStick = false;
    for (const Finger &f : fingers) {
        if (f.role != MOVE_STICK && f.role != LOOK_STICK)
            continue;
        if (f.role == MOVE_STICK)
            hasMoveStick = true;
        float r = STICK_RADIUS * height, dx = f.x - f.startX, dy = f.y - f.startY, length = sqrtf(dx * dx + dy * dy);
        if (length > r) {
            dx *= r / length;
            dy *= r / length;
        }
        DiscColor(out, f.startX, f.startY, r, 0.05f, 0.05f, 0.08f, 0.22f);
        Ring(out, f.startX, f.startY, r * 0.94f, r, 1.0f, 1.0f, 1.0f, 0.45f);
        DiscColor(out, f.startX + dx, f.startY + dy, r * 0.40f, 1.0f, 1.0f, 1.0f, 0.60f);
        Ring(out, f.startX + dx, f.startY + dy, r * 0.34f, r * 0.40f, 1.0f, 1.0f, 1.0f, 0.85f);
    }
    if (!hasMoveStick) {
        float gx = 0.40f * height, gy = 0.78f * height, gr = STICK_RADIUS * 0.72f * height;
        Ring(out, gx, gy, gr * 0.92f, gr, 1.0f, 1.0f, 1.0f, 0.22f);
        DiscColor(out, gx, gy, gr * 0.32f, 1.0f, 1.0f, 1.0f, 0.18f);
    }
}

}  // namespace touch
