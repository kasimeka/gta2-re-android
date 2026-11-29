// The touch controls, drawn by the game's renderer over every frame instead of by Android's views (which would make
// the system redraw the window whenever something moved). Kotlin draws their look (TouchControlsOverlay); this keeps
// it on the GPU and shows what is held: a press or a stick move sends a few numbers, never pixels.
#pragma once
#include <stdint.h>

// Buttons whose boxes the pressed layer holds at most: the width of the pressed mask. The layouts have up to 10.
constexpr int kMaxControlButtons = 16;
static_assert(kMaxControlButtons <= 32, "the pressed mask is a uint32_t");

extern "C" {
// GL thread, only when the look changes. Premultiplied RGBA covering the surface: everything but the knob, buttons
// released.
void gta2_gl_set_controls_layer(const void* rgba, int width, int height);
// GL thread, with the layer above. The same look with every button pressed, only over the rectangle (left, top,
// width, height; surface pixels) holding the buttons, tightly packed premultiplied RGBA; boxes: count buttons'
// (left, top, right, bottom) in surface pixels; button i shows pressed while bit i of the mask is set.
void gta2_gl_set_controls_pressed_layer(const void* rgba, int left, int top, int width, int height, const float* boxes,
                                        int count, uint32_t pressedMask);
// GL thread: no buttons are shown (the controls are hidden).
void gta2_gl_clear_controls_pressed_layer();
// Any thread, as often as touches arrive: which buttons are held (bit i: box i), and the stick's knob, a disc of
// radius r centred on (cx, cy) in surface pixels, colour 0xAARRGGBB.
void gta2_gl_set_controls_pressed(uint32_t mask);
void gta2_gl_set_controls_knob(float cx, float cy, float r, uint32_t argb);
void gta2_gl_hide_controls_knob();
}

namespace ControlsLayer
{
// A new GL context: build the program and upload the kept layers again.
void InitGl();
// The context is gone: its objects with it.
void LoseGl();
// Over the finished frame, viewport set to the surface.
void Draw(int surfaceW, int surfaceH);
} // namespace ControlsLayer
