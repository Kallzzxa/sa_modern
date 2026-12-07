// On-screen touch controls: the logic, with no SDL or GL in it (so it can be tested on any host).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <vector>

namespace touch {

// SDL_GameControllerButton's and SDL_GameControllerAxis' numbers
enum { A, B, X, Y, BACK, GUIDE, START, LSTICK, RSTICK, LSHOULDER, RSHOULDER, UP, DOWN, LEFT, RIGHT, NUM_BUTTONS };
enum { LEFTX, LEFTY, RIGHTX, RIGHTY, LTRIGGER, RTRIGGER, NUM_AXES };

struct Pad {
    bool button[NUM_BUTTONS];
    short axis[NUM_AXES];  // triggers rest at -32768: a virtual joystick's 0 is a half-held trigger
};

struct Vertex {
    float x, y;  // window pixels, from the top left
    float r, g, b, a;
};

struct Widget {
    const char *label;
    float x, y, radius;  // pixels
    int button;          // a button, or -1
    int trigger;         // an axis, or -1
};

class Controls {
public:
    Controls() { Resize(1280, 720); }
    void Resize(int width, int height);
    void Down(long long finger, float x, float y);
    void Move(long long finger, float x, float y);
    void Up(long long finger);
    void ReleaseAll();
    Pad State() const;
    const std::vector<Widget> &Widgets() const { return widgets; }
    void Build(std::vector<Vertex> &out) const;  // triangles

private:
    enum Role { IDLE, BUTTON, MOVE_STICK, LOOK_STICK };
    struct Finger {
        long long id;
        Role role;
        int widget;
        float startX, startY, x, y;
    };
    std::vector<Widget> widgets;
    std::vector<Finger> fingers;
    int width, height;
};

}  // namespace touch
