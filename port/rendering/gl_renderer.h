// The GLES3 renderer's entry points for the game's drivers and the platform: frames (gl_renderer.cpp), lighting
// (light_grid.cpp). The game's textures (game_textures.h) and the touch controls (controls_layer.h) have their own.
#pragma once
#include <stdint.h>

struct FrameCommand;
struct FrameVertex;

// Lights the shader takes per frame. The three vec4 uniform arrays use 3 * this of the fragment shader's
// uniform vectors (GLES3 guarantees 224), so it stays well below 70.
enum
{
    kMaxGlLights = 48
};

struct GLLight
{
    float x, y, z, radius;
    float r, g, b, dx;
    float dy, width, beam, ceiling;
};

#ifdef __cplusplus
extern "C" {
#endif

void gta2_gl_init();
void gta2_gl_resize(int width, int height);
void gta2_gl_shutdown();
void gta2_gl_set_lighting(float ambR, float ambG, float ambB, float lightScale, const GLLight* lights, int count);
void gta2_gl_present(const FrameCommand* cmds, int cmdCount, const FrameVertex* verts, int vertCount, int refWidth);
// The game's gamma (registry "gamma" / 10): 1 leaves colours as they are, higher brightens the mid-tones.
void gta2_gl_set_gamma(float gamma);

#ifdef __cplusplus
}
#endif
