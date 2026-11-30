#include "atlas/atlas.h"

#include <GLES3/gl3.h>

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "common/gta2_assert.h"

namespace
{
// Enough pages for every small slot of the texture pool (GameTextures asserts it).
constexpr uint32_t kMaxPages = 2;

struct Pages
{
    std::array<GLuint, kMaxPages> names{};
    uint32_t count{};
};

std::optional<Pages> gPages;
// One bordered cell's texels, reused by every upload.
std::array<uint8_t, Atlas::kBorderedBytes> gBordered{};
} // namespace

namespace Atlas
{
void InitGl(uint32_t pages)
{
    GTA2_ASSERT(!gPages, "atlas given a GL context twice");
    GTA2_ASSERT(pages > 0 && pages <= kMaxPages, "atlas of %u pages, at most %u", pages, kMaxPages);
    Pages made{.names = {}, .count = pages};
    glGenTextures(static_cast<GLsizei>(pages), made.names.data());
    for (const GLuint name : std::span(made.names).first(pages))
    {
        glBindTexture(GL_TEXTURE_2D, name);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, kPageSide, kPageSide);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    gPages = made;
}

void LoseGl()
{
    gPages.reset();
}

auto PageName(uint32_t page) -> GLuint
{
    GTA2_ASSERT(gPages.has_value(), "atlas page asked for without a GL context");
    GTA2_ASSERT(page < gPages->count, "atlas page %u of %u", page, gPages->count);
    return gPages->names.at(page);
}

void Upload(uint32_t cellIndex, Extent size, std::span<const uint8_t> rgba)
{
    const Cell cell = CellOf(cellIndex);
    WithBorder(rgba, size, gBordered);
    glBindTexture(GL_TEXTURE_2D, PageName(cell.page));
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(cell.x - kBorder), static_cast<GLint>(cell.y - kBorder),
                    static_cast<GLsizei>(size.w + (2 * kBorder)), static_cast<GLsizei>(size.h + (2 * kBorder)), GL_RGBA,
                    GL_UNSIGNED_BYTE, gBordered.data());
}
} // namespace Atlas
