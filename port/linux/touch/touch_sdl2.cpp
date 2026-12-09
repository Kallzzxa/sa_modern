// SPDX-License-Identifier: GPL-3.0-or-later
#include "touch_sdl2.h"

#include <SDL_opengles2.h>
#include <stdio.h>

#include <atomic>
#include <mutex>

#include "touch_controls.h"

namespace {

touch::Controls controls;
std::mutex lock;  // events come on the main thread, drawing on the render queue's
std::atomic<bool> playing{false};
SDL_Joystick *joystick;
int width, height;

void Apply()  // with the lock held
{
    touch::Pad pad = controls.State();
    // PC pauses only on Esc (JOYBUTTON_TWELVE is ignored on pad 0), so forward the II button as Escape
    static bool startHeld = false;
    bool startNow = pad.button[touch::START];
    if (startNow != startHeld) {
        startHeld = startNow;
        SDL_Event esc;
        SDL_memset(&esc, 0, sizeof(esc));
        esc.type = startNow ? SDL_KEYDOWN : SDL_KEYUP;
        esc.key.state = startNow ? SDL_PRESSED : SDL_RELEASED;
        esc.key.keysym.sym = SDLK_ESCAPE;
        esc.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
        SDL_PushEvent(&esc);
    }
    if (!joystick)
        return;
    for (int i = 0; i < touch::NUM_BUTTONS; i++)
        SDL_JoystickSetVirtualButton(joystick, i, pad.button[i]);
    for (int i = 0; i < touch::NUM_AXES; i++)
        SDL_JoystickSetVirtualAxis(joystick, i, pad.axis[i]);
}

GLuint Compile(GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    return shader;
}

// RWMBR caches the GL state it set, so everything touched here is put back
struct Attribute {
    GLint enabled, size, stride, type, normalized, buffer;
    void *pointer;
    void Save(GLuint i)
    {
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &enabled);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_SIZE, &size);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &stride);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_TYPE, &type);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &normalized);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &buffer);
        glGetVertexAttribPointerv(i, GL_VERTEX_ATTRIB_ARRAY_POINTER, &pointer);
    }
    void Restore(GLuint i)
    {
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glVertexAttribPointer(i, size, type, (GLboolean)normalized, stride, pointer);
        if (enabled)
            glEnableVertexAttribArray(i);
        else
            glDisableVertexAttribArray(i);
    }
};

}  // namespace

void PortTouchInit()
{
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_VirtualJoystickDesc desc;
    SDL_memset(&desc, 0, sizeof(desc));
    desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    desc.naxes = touch::NUM_AXES;
    desc.nbuttons = touch::NUM_BUTTONS;
    desc.name = "Touch controls";
    int device = SDL_JoystickAttachVirtualEx(&desc);
    if (device < 0 || !(joystick = SDL_JoystickOpen(device))) {
        fprintf(stderr, "touch: %s\n", SDL_GetError());
        return;
    }
    std::lock_guard<std::mutex> guard(lock);
    Apply();  // the triggers at rest
}

bool PortTouchEvent(const SDL_Event &sdl)
{
    if (sdl.type != SDL_FINGERDOWN && sdl.type != SDL_FINGERMOTION && sdl.type != SDL_FINGERUP)
        return false;
    std::lock_guard<std::mutex> guard(lock);
    // a finger's position is 0..1 of the window
    float x = sdl.tfinger.x * width, y = sdl.tfinger.y * height;
    if (sdl.type == SDL_FINGERUP)
        controls.Up(sdl.tfinger.fingerId);
    else if (playing && width > 0) {
        if (sdl.type == SDL_FINGERDOWN)
            controls.Down(sdl.tfinger.fingerId, x, y);
        else
            controls.Move(sdl.tfinger.fingerId, x, y);
    }
    Apply();
    return true;
}

void PortTouchSetPlaying(bool now)
{
    if (playing.exchange(now) == now)
        return;
    // in play a finger must not also be the mouse (a tap would fire)
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, now ? "0" : "1");
    std::lock_guard<std::mutex> guard(lock);
    controls.ReleaseAll();
    Apply();
}

void PortTouchDraw(SDL_Window *window)
{
    int w, h;
    SDL_GL_GetDrawableSize(window, &w, &h);
    static std::vector<touch::Vertex> vertices;
    {
        std::lock_guard<std::mutex> guard(lock);
        if (w != width || h != height) {
            width = w;
            height = h;
            controls.Resize(w, h);
            Apply();
        }
        if (!playing)
            return;
        controls.Build(vertices);
    }

    GLint program, buffer, framebuffer, viewport[4], srcRGB, dstRGB, srcA, dstA, eqRGB, eqA;
    GLboolean mask[4];
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_BLEND_SRC_RGB, &srcRGB);
    glGetIntegerv(GL_BLEND_DST_RGB, &dstRGB);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &dstA);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &eqRGB);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &eqA);
    glGetBooleanv(GL_COLOR_WRITEMASK, mask);
    const GLenum caps[] = {GL_BLEND, GL_DEPTH_TEST, GL_CULL_FACE, GL_SCISSOR_TEST, GL_STENCIL_TEST};
    GLboolean was[5];
    for (int i = 0; i < 5; i++)
        was[i] = glIsEnabled(caps[i]);
    Attribute attributes[2];
    attributes[0].Save(0);
    attributes[1].Save(1);

    static GLuint ours, vbo;
    if (!ours || !glIsProgram(ours)) {
        ours = glCreateProgram();
        GLuint vs = Compile(GL_VERTEX_SHADER,
                            "attribute vec2 p; attribute vec4 c; uniform vec2 s; varying mediump vec4 v;"
                            "void main() { v = c; gl_Position = vec4(p.x / s.x * 2.0 - 1.0,"
                            " 1.0 - p.y / s.y * 2.0, 0.0, 1.0); }");
        GLuint fs = Compile(GL_FRAGMENT_SHADER,
                            "varying mediump vec4 v; void main() { gl_FragColor = v; }");
        glAttachShader(ours, vs);
        glAttachShader(ours, fs);
        glBindAttribLocation(ours, 0, "p");
        glBindAttribLocation(ours, 1, "c");
        glLinkProgram(ours);
        glDeleteShader(vs);
        glDeleteShader(fs);
        glGenBuffers(1, &vbo);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (int i = 1; i < 5; i++)
        glDisable(caps[i]);
    glUseProgram(ours);
    glUniform2f(glGetUniformLocation(ours, "s"), (float)w, (float)h);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(touch::Vertex), vertices.data(), GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(touch::Vertex), (void *)0);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(touch::Vertex), (void *)(2 * sizeof(float)));
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)vertices.size());

    attributes[0].Restore(0);
    attributes[1].Restore(1);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glUseProgram(program);
    for (int i = 0; i < 5; i++) {
        if (was[i])
            glEnable(caps[i]);
        else
            glDisable(caps[i]);
    }
    glBlendFuncSeparate(srcRGB, dstRGB, srcA, dstA);
    glBlendEquationSeparate(eqRGB, eqA);
    glColorMask(mask[0], mask[1], mask[2], mask[3]);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
}
