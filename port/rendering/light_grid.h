// Clustered lighting for the scene shader: this frame's lights (gta2_gl_set_lighting in rendering/gl_renderer.h) and a
// world grid over them, each cell listing the lights that reach it, so a pixel weighs only its own cell's few lights
// instead of every light in the frame. The grid goes to the GPU as a 4 KB texture, only when it changed.
#pragma once
#include <GLES3/gl3.h>

namespace LightGrid
{
// 16 cells a side over the lights' extent (some 60 blocks): a few blocks a cell.
constexpr int kCells = 16;
// Lights listed per cell at most.
constexpr int kSlots = 16;

// A new GL context, with the scene program linked: its uniforms, the grid on texture unit 2.
void InitGl(GLuint program);
// With the scene program in use: the frame's ambient, lights and grid.
void Apply();
// Lights in this frame (GTA2_PERF).
int Count();
} // namespace LightGrid
