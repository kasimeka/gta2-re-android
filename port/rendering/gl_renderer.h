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
void gta2_gl_upload_texture(int id, int w, int h, const void* rgba);
void gta2_gl_free_texture(int id);
void gta2_gl_free_all_textures();
void gta2_gl_set_lighting(float ambR, float ambG, float ambB, float lightScale, const GLLight* lights, int count);
void gta2_gl_present(const FrameCommand* cmds, int cmdCount, const FrameVertex* verts, int vertCount, int refWidth);
void gta2_gl_re_present();
// The game's gamma (registry "gamma" / 10): 1 leaves colours as they are, higher brightens the mid-tones.
void gta2_gl_set_gamma(float gamma);

// The touch controls, drawn by this renderer over every frame instead of by Android's views (which would make the
// system redraw the whole window whenever the stick moved). The layer: premultiplied RGBA covering the surface,
// copied to the GPU here (GL thread), only when it changed. The knob: a disc of radius r centred on (cx, cy) in
// surface pixels, colour 0xAARRGGBB; moving it uploads nothing.
void gta2_gl_set_controls_layer(const void* rgba, int width, int height);
void gta2_gl_set_controls_knob(float cx, float cy, float r, uint32_t argb, int visible);

#ifdef __cplusplus
}
#endif
