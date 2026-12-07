// The touch controls on SDL2 and GL ES 2: a virtual game controller, which PC's DirectInput code sees as any pad.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <SDL.h>

void PortTouchInit();                       // after SDL's joystick subsystem
bool PortTouchEvent(const SDL_Event &sdl);  // true: a finger event, used up
void PortTouchSetPlaying(bool playing);     // shown in play; in the menus a finger is the mouse
void PortTouchDraw(SDL_Window *window);     // on the GL context's thread, before the swap
