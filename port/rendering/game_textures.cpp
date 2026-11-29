// The game's textures (see game_textures.h).
#include "rendering/game_textures.h"
#include "rendering/gl_renderer.h"

#include <unordered_map>
#include <vector>

namespace
{
struct KeptTexture
{
    int w;
    int h;
    std::vector<uint8_t> rgba;
};

bool gGlLive = false;
GLuint gWhite = 0;
std::unordered_map<int, GLuint> gNames;
std::unordered_map<int, KeptTexture> gKept;
std::vector<int> gPending; // ids in gKept waiting for a context

void UploadNow(int id, const KeptTexture& t)
{
    const auto it = gNames.find(id);
    GLuint name = 0;
    if (it != gNames.end())
    {
        name = it->second;
    }
    else
    {
        glGenTextures(1, &name);
        gNames[id] = name;
    }
    glBindTexture(GL_TEXTURE_2D, name);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, t.w, t.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, t.rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
} // namespace

namespace GameTextures
{
void InitGl()
{
    gNames.clear();
    glGenTextures(1, &gWhite);
    glBindTexture(GL_TEXTURE_2D, gWhite);
    const uint32_t white = 0xFFFFFFFFu;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gGlLive = true;
    // Every kept texture, the pending ones among them.
    for (const auto& [id, t] : gKept)
    {
        UploadNow(id, t);
    }
    gPending.clear();
}

void LoseGl()
{
    gGlLive = false;
    gNames.clear();
    gWhite = 0;
}

int PendingCount()
{
    return static_cast<int>(gPending.size());
}

void FlushPending()
{
    if (!gGlLive)
    {
        return;
    }
    for (const int id : gPending)
    {
        const auto it = gKept.find(id);
        if (it != gKept.end())
        {
            UploadNow(id, it->second);
        }
    }
    gPending.clear();
}

GLuint GlName(uint32_t id)
{
    if (id == 0)
    {
        return gWhite;
    }
    const auto it = gNames.find(static_cast<int>(id));
    return it != gNames.end() ? it->second : gWhite;
}
} // namespace GameTextures

extern "C" {

void gta2_gl_upload_texture(int id, int w, int h, const void* rgba)
{
    if (!rgba || w <= 0 || h <= 0)
    {
        return;
    }
    const size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
    const auto* p = static_cast<const uint8_t*>(rgba);
    KeptTexture& kept = gKept[id];
    kept.w = w;
    kept.h = h;
    kept.rgba.assign(p, p + bytes);
    if (gGlLive)
    {
        UploadNow(id, kept);
    }
    else
    {
        gPending.push_back(id);
    }
}

void gta2_gl_free_texture(int id)
{
    gKept.erase(id);
    const auto it = gNames.find(id);
    if (it != gNames.end())
    {
        if (gGlLive)
        {
            glDeleteTextures(1, &it->second);
        }
        gNames.erase(it);
    }
}

void gta2_gl_free_all_textures()
{
    if (gGlLive)
    {
        for (auto& [id, name] : gNames)
        {
            glDeleteTextures(1, &name);
        }
    }
    gNames.clear();
    gKept.clear();
    gPending.clear();
}

} // extern "C"
