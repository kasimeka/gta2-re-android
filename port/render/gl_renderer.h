#pragma once
#include <stdint.h>

struct FrameCommand;
struct FrameVertex;

#ifdef __cplusplus
extern "C" {
#endif

void gta2_gl_init();
void gta2_gl_resize(int width, int height);
void gta2_gl_shutdown();
void gta2_gl_upload_texture(int id, int w, int h, const void* rgba);
void gta2_gl_free_texture(int id);
void gta2_gl_free_all_textures();
void gta2_gl_present(const FrameCommand* cmds, int cmdCount, const FrameVertex* verts, int vertCount, int refWidth);
void gta2_gl_re_present();

#ifdef __cplusplus
}
#endif
