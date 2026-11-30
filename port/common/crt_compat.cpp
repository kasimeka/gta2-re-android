// MSVC C-runtime behaviour the game relies on, for the Android build.
//
// wchar_t is 2 bytes here (-fshort-wchar) while the C library assumes 4, so
// the wide-string functions the game uses are reimplemented over UTF-16.
// File paths arrive Windows-style ("data\\Bil.sty"); the imported game files
// are stored lowercased with '/' separators, and every path is normalised the
// same way before it reaches the filesystem.
#include <cctype>
#include <cerrno>
#include <cwchar>
#include <cstdlib>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fnmatch.h>
#include <io.h>
#include <cstdint>
#include <ctime>

#include <algorithm>
#include <array>
#include <charconv>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <time.h> // NOLINT(modernize-deprecated-headers): clock_gettime is POSIX, not in <ctime>
#include <variant>
#include <vector>

#include "common/normalise_path.h"

// NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr,cppcoreguidelines-pro-type-vararg,modernize-use-std-print,cppcoreguidelines-pro-bounds-array-to-pointer-decay,cppcoreguidelines-owning-memory,bugprone-easily-swappable-parameters): the C runtime's interface: raw strings and buffers, printf-style calls, handles the caller owns, fixed signatures

#undef fopen
#undef fclose
#undef remove
#undef wcslen
#undef wcscpy
#undef wcsncpy
#undef wcscmp
#undef wcstombs
#undef mbstowcs
#undef swprintf
#undef vswprintf

namespace
{
using PathBuffer = std::array<char, kMaxPath>;

constexpr std::optional<MediaDir> kTestMedia = MediaDir::Parse("/sdcard/Android/media/App//");
static_assert(kTestMedia.has_value());

constexpr auto NormalisesWithoutMedia(std::string_view path, std::string_view expected) -> bool
{
    PathBuffer out{};
    const size_t length = NormalisePath(path, std::nullopt, out);
    return std::string_view(out.data(), length) == expected;
}
static_assert(NormalisesWithoutMedia(R"(data\attract\attr1.rep)", "data/attract/attr1.rep"));

constexpr auto NormalisesTo(std::string_view path, std::string_view expected) -> bool
{
    PathBuffer out{};
    const size_t length = NormalisePath(path, kTestMedia, out);
    return std::string_view(out.data(), length) == expected && out[length] == '\0';
}
static_assert(NormalisesTo("data\\Bil.STY", "data/bil.sty"));
static_assert(NormalisesTo(R"(.\.\data\x)", "data/x"));
static_assert(NormalisesTo("./", "./"));
static_assert(NormalisesTo("C:\\GTAUDIO\\Bil.wav", "data/gtaudio/bil.wav"));
static_assert(NormalisesTo("c:/gtaudi", "c:/gtaudi"));
static_assert(NormalisesTo("player\\PlySlot0.dat", "/sdcard/Android/media/App/player/plyslot0.dat"));
static_assert(NormalisesTo(R"(.\player\hiscores.hsc)", "/sdcard/Android/media/App/player/hiscores.hsc"));
static_assert(NormalisesTo("players\\x", "players/x"));
static_assert(!MediaDir::Parse("relative/dir"));
static_assert(!MediaDir::Parse("/"));
static_assert(!MediaDir::Parse(std::string_view("/a\0b", 4)));

// MSVC wide printf: %s and %c take wide arguments and %S a narrow one, the reverse of C99; h makes %s and %c narrow,
// l and w make %S wide. Bounds of one conversion: every flag at most once, and no field wider than the buffers the
// game formats into.
constexpr size_t kMaxFlags = 5;
constexpr int kMaxFieldWidth = 1024;
// '%', the flags, "*.*", "ll", the conversion, NUL.
constexpr size_t kMaxNarrowSpec = 1 + kMaxFlags + 3 + 2 + 1 + 1;
constexpr size_t kMaxNumberChars = 512;
constexpr int kDecimalBase = 10;
// itoa: 32 binary digits and the terminator.
constexpr size_t kMaxItoaChars = 33;
// Wide characters from here up have no single-byte form.
constexpr wchar_t kFirstNonLatin1 = 0x100;

enum class Length : uint8_t
{
    Default,
    Short,
    Long,
    LongLong,
};
constexpr size_t kLengthCount = 4;
constexpr std::array<std::string_view, kLengthCount> kLengthSpec = {"", "h", "l", "ll"};

// What a conversion reads from the arguments, and so how it is written.
enum class Argument : uint8_t
{
    Percent,
    WideChar,
    NarrowChar,
    WideString,
    NarrowString,
    Int,
    Long,
    LongLong,
    Double,
    Pointer,
};

// A conversion's argument for each Length, in Length's order; nullopt where the pair is invalid.
using ByLength = std::array<std::optional<Argument>, kLengthCount>;

constexpr auto ArgumentsFor(wchar_t conversion) -> std::optional<ByLength>
{
    using enum Argument;
    switch (conversion)
    {
    case L'%':
        return ByLength{Percent, std::nullopt, std::nullopt, std::nullopt};
    case L'c':
        return ByLength{WideChar, NarrowChar, WideChar, std::nullopt};
    case L's':
        return ByLength{WideString, NarrowString, WideString, std::nullopt};
    case L'S':
        return ByLength{NarrowString, NarrowString, WideString, std::nullopt};
    case L'd':
    case L'i':
    case L'u':
    case L'x':
    case L'X':
    case L'o':
        return ByLength{Int, Int, Long, LongLong};
    case L'f':
    case L'g':
    case L'e':
        return ByLength{Double, std::nullopt, Double, std::nullopt};
    case L'p':
        return ByLength{Pointer, std::nullopt, std::nullopt, std::nullopt};
    default:
        return std::nullopt;
    }
}

constexpr auto ArgumentFor(wchar_t conversion, Length length) -> std::optional<Argument>
{
    return ArgumentsFor(conversion).and_then([length](const ByLength& byLength) {
        return byLength[static_cast<size_t>(length)];
    });
}

struct FromArgument
{
    auto operator==(const FromArgument&) const -> bool = default;
};
using Count = std::variant<int, FromArgument>;

struct Directive
{
    std::array<char, kMaxFlags + 1> flags; // NUL-terminated
    Count width;
    std::optional<Count> precision;
    Length length;
    wchar_t conversion;
    Argument argument;
};

template <typename T>
struct Parsed
{
    T value;
    const wchar_t* next;
};

constexpr auto IsDigit(wchar_t character) -> bool
{
    return character >= L'0' && character <= L'9';
}

constexpr auto IsFlag(wchar_t character) -> bool
{
    return character == L'-' || character == L'+' || character == L' ' || character == L'#' || character == L'0';
}

constexpr auto ParseCount(const wchar_t* cursor) -> Parsed<std::optional<Count>>
{
    if (*cursor == L'*')
    {
        return {.value = FromArgument{}, .next = cursor + 1};
    }
    if (!IsDigit(*cursor))
    {
        return {.value = std::nullopt, .next = cursor};
    }
    int n = 0;
    for (; IsDigit(*cursor); ++cursor)
    {
        n = n * kDecimalBase + (*cursor - L'0');
        GTA2_ASSERT(n <= kMaxFieldWidth, "wide printf field wider than kMaxFieldWidth %d", kMaxFieldWidth);
    }
    return {.value = n, .next = cursor};
}

constexpr auto ParseLength(const wchar_t* cursor) -> Parsed<Length>
{
    switch (*cursor)
    {
    case L'h':
        return {.value = Length::Short, .next = cursor + 1};
    case L'l':
        return cursor[1] == L'l' ? Parsed<Length>{.value = Length::LongLong, .next = cursor + 2}
                            : Parsed<Length>{.value = Length::Long, .next = cursor + 1};
    case L'w':
        return {.value = Length::Long, .next = cursor + 1};
    default:
        return {.value = Length::Default, .next = cursor};
    }
}

// f points just past the '%'.
constexpr auto ParseDirective(const wchar_t* cursor) -> Parsed<Directive>
{
    std::array<char, kMaxFlags + 1> flags{};
    size_t flagCount = 0;
    for (; IsFlag(*cursor); ++cursor)
    {
        GTA2_ASSERT(flagCount < kMaxFlags, "wide printf directive with more than kMaxFlags %zu flags", kMaxFlags);
        flags[flagCount++] = static_cast<char>(*cursor);
    }
    const Parsed<std::optional<Count>> width = ParseCount(cursor);
    const bool hasPrecision = *width.next == L'.';
    const Parsed<std::optional<Count>> precision =
        hasPrecision ? ParseCount(width.next + 1)
                     : Parsed<std::optional<Count>>{.value = std::nullopt, .next = width.next};
    const Parsed<Length> length = ParseLength(precision.next);
    const wchar_t conversion = *length.next;
    const std::optional<Argument> argument = ArgumentFor(conversion, length.value);
    GTA2_ASSERT(argument.has_value(), "unknown wide printf conversion %#x (length modifier %d)",
                static_cast<unsigned>(conversion), static_cast<int>(length.value));
    return {
        .value =
            Directive{
                .flags = flags,
                .width = width.value.value_or(0),
                .precision = hasPrecision ? std::optional(precision.value.value_or(0)) : std::nullopt,
                .length = length.value,
                .conversion = conversion,
                .argument = *argument, // asserted above
            },
        .next = length.next + 1,
    };
}

constexpr auto ParsesTo(const wchar_t* format, Count width, std::optional<Count> precision, Argument argument) -> bool
{
    const Parsed<Directive> parsed = ParseDirective(format);
    return parsed.value.width == width && parsed.value.precision == precision && parsed.value.argument == argument &&
           *parsed.next == L'!';
}
static_assert(ParsesTo(L"d!", 0, std::nullopt, Argument::Int));
static_assert(ParsesTo(L"02d!", 2, std::nullopt, Argument::Int));
static_assert(ParsesTo(L"3.3f!", 3, 3, Argument::Double));
static_assert(ParsesTo(L".1f!", 0, 1, Argument::Double));
static_assert(ParsesTo(L"*.*s!", FromArgument{}, Count{FromArgument{}}, Argument::WideString));
static_assert(ParsesTo(L"hs!", 0, std::nullopt, Argument::NarrowString));
static_assert(ParsesTo(L"S!", 0, std::nullopt, Argument::NarrowString));
static_assert(ParsesTo(L"ld!", 0, std::nullopt, Argument::Long));
static_assert(ParsesTo(L"lld!", 0, std::nullopt, Argument::LongLong));
static_assert(ParsesTo(L"%!", 0, std::nullopt, Argument::Percent));

// The snprintf spec for a numeric directive, with width (and precision, if given) passed as arguments.
constexpr auto NarrowSpec(const Directive& directive, bool withPrecision) -> std::array<char, kMaxNarrowSpec>
{
    std::array<char, kMaxNarrowSpec> spec{};
    auto* cursor = spec.begin();
    *cursor++ = '%';
    cursor = std::ranges::copy(std::string_view(directive.flags.data()), cursor).out;
    *cursor++ = '*';
    cursor = withPrecision ? std::ranges::copy(std::string_view(".*"), cursor).out : cursor;
    cursor = std::ranges::copy(kLengthSpec[static_cast<size_t>(directive.length)], cursor).out;
    *cursor = static_cast<char>(directive.conversion);
    return spec;
}

constexpr auto Widen(char character) -> wchar_t
{
    return static_cast<unsigned char>(character);
}

constexpr auto Widen(wchar_t character) -> wchar_t
{
    return character;
}

template <typename Char>
auto Prefix(const Char* text, std::optional<int> precision) -> std::span<const Char>
{
    const size_t limit = precision ? static_cast<size_t>(*precision) : SIZE_MAX;
    size_t n = 0;
    while (n < limit && text[n])
    {
        ++n;
    }
    return {text, n};
}

class WideWriter
{
  public:
    explicit WideWriter(std::span<wchar_t> out) : out_(out)
    {
        GTA2_ASSERT(!out.empty(), "wide printf into an empty buffer");
    }

    void Put(wchar_t character)
    {
        GTA2_ASSERT(length_ + 1 < out_.size(), "wide printf output past its %zu-char buffer", out_.size());
        out_[length_++] = character;
    }

    void PutRepeated(wchar_t character, size_t count)
    {
        for (size_t i = 0; i < count; ++i)
        {
            Put(character);
        }
    }

    auto Finish() -> size_t
    {
        out_[length_] = 0;
        return length_;
    }

  private:
    std::span<wchar_t> out_;
    size_t length_ = 0;
};

// A negative width from the arguments means left-justified, as in printf.
template <typename Char>
void PutPadded(WideWriter& out, std::span<const Char> text, const Directive& directive, int width)
{
    const bool left = width < 0 || std::string_view(directive.flags.data()).contains('-');
    const auto field = static_cast<size_t>(std::abs(width));
    const size_t padding = field > text.size() ? field - text.size() : 0;
    out.PutRepeated(L' ', left ? 0 : padding);
    for (const Char character : text)
    {
        out.Put(Widen(character));
    }
    out.PutRepeated(L' ', left ? padding : 0);
}

template <typename T>
void PutNumber(WideWriter& out, const Directive& directive, int width, std::optional<int> precision, T value)
{
    const std::array<char, kMaxNarrowSpec> spec = NarrowSpec(directive, precision.has_value());
    std::array<char, kMaxNumberChars> text{};
    const int n = precision ? snprintf(text.data(), text.size(), spec.data(), width, *precision, value)
                            : snprintf(text.data(), text.size(), spec.data(), width, value);
    GTA2_ASSERT(n >= 0 && static_cast<size_t>(n) < text.size(),
                "wide printf %s gave %d chars, past kMaxNumberChars %zu", spec.data(), n, kMaxNumberChars);
    for (const char character : std::span(text.data(), static_cast<size_t>(n)))
    {
        out.Put(Widen(character));
    }
}

auto ResolveCount(const Count& count, va_list& args) -> int
{
    const int* literal = std::get_if<int>(&count);
    const int value = (literal != nullptr) ? *literal : va_arg(args, int);
    GTA2_ASSERT(value >= -kMaxFieldWidth && value <= kMaxFieldWidth,
                "wide printf width or precision %d past kMaxFieldWidth %d", value, kMaxFieldWidth);
    return value;
}

// A negative precision from the arguments means none, as in printf.
auto ResolvePrecision(const std::optional<Count>& count, va_list& args) -> std::optional<int>
{
    if (!count)
    {
        return std::nullopt;
    }
    const int precision = ResolveCount(*count, args);
    return precision < 0 ? std::nullopt : std::optional(precision);
}

void PutDirective(WideWriter& out, const Directive& directive, va_list& args)
{
    const int width = ResolveCount(directive.width, args);
    const std::optional<int> precision = ResolvePrecision(directive.precision, args);
    switch (directive.argument)
    {
    case Argument::Percent:
        out.Put(L'%');
        return;
    case Argument::WideChar:
    {
        const auto character = static_cast<wchar_t>(va_arg(args, int));
        PutPadded(out, std::span(&character, 1), directive, width);
        return;
    }
    case Argument::NarrowChar:
    {
        const char character = static_cast<char>(va_arg(args, int));
        PutPadded(out, std::span(&character, 1), directive, width);
        return;
    }
    case Argument::WideString:
    {
        const wchar_t* str = va_arg(args, const wchar_t*);
        PutPadded(out, Prefix((str != nullptr) ? str : L"(null)", precision), directive, width);
        return;
    }
    case Argument::NarrowString:
    {
        const char* str = va_arg(args, const char*);
        PutPadded(out, Prefix((str != nullptr) ? str : "(null)", precision), directive, width);
        return;
    }
    case Argument::Int:
        PutNumber(out, directive, width, precision, va_arg(args, int));
        return;
    case Argument::Long:
        PutNumber(out, directive, width, precision, va_arg(args, long));
        return;
    case Argument::LongLong:
        PutNumber(out, directive, width, precision, va_arg(args, long long));
        return;
    case Argument::Double:
        PutNumber(out, directive, width, precision, va_arg(args, double));
        return;
    case Argument::Pointer:
        GTA2_ASSERT(!precision, "wide printf %%p takes no precision");
        PutNumber(out, directive, width, std::nullopt, va_arg(args, void*));
        return;
    }
}
} // namespace

extern "C" {

auto gta2_wcslen(const wchar_t* str) -> size_t
{
    size_t n = 0;
    while (str[n] != 0U)
    {
        ++n;
    }
    return n;
}

auto gta2_wcscpy(wchar_t* dst, const wchar_t* src) -> wchar_t*
{
    wchar_t* r = dst;
    while ((*dst++ = *src++) != 0U)
    {
    }
    return r;
}

auto gta2_wcsncpy(wchar_t* dst, const wchar_t* src, size_t n) -> wchar_t*
{
    size_t i = 0;
    for (; i < n && (src[i] != 0U); ++i)
    {
        dst[i] = src[i];
    }
    for (; i < n; ++i)
    {
        dst[i] = 0;
    }
    return dst;
}

auto gta2_wcscmp(const wchar_t* a, const wchar_t* b) -> int
{
    while ((*a != 0U) && *a == *b)
    {
        ++a;
        ++b;
    }
    return static_cast<int>(static_cast<unsigned short>(*a)) - static_cast<int>(static_cast<unsigned short>(*b));
}

auto gta2_wcstombs(char* dst, const wchar_t* src, size_t n) -> size_t
{
    size_t i = 0;
    for (; src[i] != 0U; ++i)
    {
        if (dst != nullptr)
        {
            if (i >= n)
            {
                return n;
            }
            dst[i] = src[i] < kFirstNonLatin1 ? static_cast<char>(src[i]) : '?';
        }
    }
    if ((dst != nullptr) && i < n)
    {
        dst[i] = 0;
    }
    return i;
}

auto gta2_mbstowcs(wchar_t* dst, const char* src, size_t n) -> size_t
{
    size_t i = 0;
    for (; src[i] != 0; ++i)
    {
        if (dst != nullptr)
        {
            if (i >= n)
            {
                return n;
            }
            dst[i] = static_cast<unsigned char>(src[i]);
        }
    }
    if ((dst != nullptr) && i < n)
    {
        dst[i] = 0;
    }
    return i;
}

auto gta2_vswprintf_bounded(wchar_t* buf, size_t capacity, const wchar_t* fmt, va_list callerArgs) -> int
{
    WideWriter out({buf, capacity});
    va_list args;
    va_copy(args, callerArgs);
    for (const wchar_t* cursor = fmt; *cursor != 0U;)
    {
        if (*cursor != L'%')
        {
            out.Put(*cursor++);
            continue;
        }
        const Parsed<Directive> directive = ParseDirective(cursor + 1);
        PutDirective(out, directive.value, args);
        cursor = directive.next;
    }
    va_end(args);
    return static_cast<int>(out.Finish());
}

auto gta2_itoa(int value, char* buf, int radix) -> char*
{
    GTA2_ASSERT(radix >= 2 && radix <= 36, "itoa radix %d outside 2..36", radix);
    if (radix == kDecimalBase)
    {
        sprintf(buf, "%d", value);
        return buf;
    }
    // MSVC prints other radixes as the unsigned bit pattern.
    std::array<char, kMaxItoaChars> digits{};
    const std::to_chars_result printed =
        std::to_chars(digits.data(), digits.data() + digits.size() - 1, static_cast<unsigned>(value), radix);
    GTA2_ASSERT(printed.ec == std::errc{}, "itoa of %d in radix %d past kMaxItoaChars", value, radix);
    const auto length = static_cast<size_t>(printed.ptr - digits.data());
    memcpy(buf, digits.data(), length);
    buf[length] = 0;
    return buf;
}

auto gta2_itow(int value, wchar_t* buf, int radix) -> wchar_t*
{
    std::array<char, kMaxItoaChars> tmp{};
    gta2_itoa(value, tmp.data(), radix);
    size_t i = 0;
    for (; tmp[i] != 0; ++i)
    {
        buf[i] = static_cast<unsigned char>(tmp[i]);
    }
    buf[i] = 0;
    return buf;
}

auto gta2_strupr(char* str) -> char*
{
    for (char* cursor = str; *cursor != 0; ++cursor)
    {
        *cursor = static_cast<char>(toupper(static_cast<unsigned char>(*cursor)));
    }
    return str;
}

auto gta2_fopen(const char* path, const char* mode) -> FILE*
{
    PathBuffer norm;
    NormalisePath(path, norm);
    FILE* file = fopen(norm.data(), mode);
    if (file == nullptr)
    {
        fprintf(stderr, "fopen(\"%s\" -> \"%s\", \"%s\"): %s\n", path, norm.data(), mode, strerror(errno));
    }
    return file;
}

auto gta2_fclose(FILE* file) -> int
{
    return fclose(file);
}

auto gta2_remove(const char* path) -> int
{
    PathBuffer norm;
    NormalisePath(path, norm);
    return remove(norm.data());
}

// Monotonic milliseconds, so the game never sees time jump or run backwards.
auto gta2_port_now_ms() -> double
{
    constexpr double kMsPerSecond = 1000.0;
    constexpr double kMsPerNs = 1e-6;
    timespec stamp{};
    clock_gettime(CLOCK_MONOTONIC, &stamp);
    return (static_cast<double>(stamp.tv_sec) * kMsPerSecond) + (static_cast<double>(stamp.tv_nsec) * kMsPerNs);
}

} // extern "C"

// Called by winmain.cpp; cppcheck mistakes it for unused because MSVC's _stat is also a struct.
// cppcheck-suppress unusedFunction
auto _stat(const char* path, struct _stat* out) -> int
{
    PathBuffer norm;
    NormalisePath(path, norm);
    return stat(norm.data(), out);
}

// _findfirst/_findnext/_findclose over the game folder on disk.
namespace
{
struct FindState
{
    std::vector<std::string> names;
    std::string dir;
    size_t next = 0;
};

void FillFindData(const FindState& search, const std::string& name, _finddata_t* data)
{
    memset(data, 0, sizeof(*data));
    strncpy(data->name, name.c_str(), sizeof(data->name) - 1);
    struct stat info{};
    const std::string full = search.dir.empty() ? name : search.dir + "/" + name;
    if (stat(full.c_str(), &info) == 0)
    {
        data->size = static_cast<unsigned long>(info.st_size);
        data->time_write = info.st_mtime;
        data->attrib = S_ISDIR(info.st_mode) ? _A_SUBDIR : _A_NORMAL;
    }
}
} // namespace

extern "C" auto _findfirst(const char* pattern, struct _finddata_t* data) -> intptr_t
{
    PathBuffer buffer;
    const std::string_view norm(buffer.data(), NormalisePath(pattern, buffer));
    auto* search = new FindState();
    const size_t slash = norm.rfind('/');
    search->dir = slash == std::string_view::npos ? std::string_view{} : norm.substr(0, slash);
    const char* mask = slash == std::string_view::npos ? buffer.data() : buffer.data() + slash + 1;
    if (DIR* dir = opendir(search->dir.empty() ? "." : search->dir.c_str()))
    {
        while (dirent* entry = readdir(dir))
        {
            if ((strcmp(entry->d_name, ".") != 0) && (strcmp(entry->d_name, "..") != 0) && fnmatch(mask, entry->d_name, 0) == 0)
            {
                search->names.emplace_back(entry->d_name);
            }
        }
        closedir(dir);
    }
    if (search->names.empty())
    {
        delete search;
        return -1;
    }
    FillFindData(*search, search->names[search->next++], data);
    return reinterpret_cast<intptr_t>(search);
}

extern "C" auto _findnext(intptr_t handle, struct _finddata_t* data) -> int
{
    auto* search = reinterpret_cast<FindState*>(handle);
    if ((search == nullptr) || search->next >= search->names.size())
    {
        return -1;
    }
    FillFindData(*search, search->names[search->next++], data);
    return 0;
}

extern "C" auto _findclose(intptr_t handle) -> int
{
    if (handle == -1 || handle == 0)
    {
        return -1;
    }
    delete reinterpret_cast<FindState*>(handle);
    return 0;
}
// NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr,cppcoreguidelines-pro-type-vararg,modernize-use-std-print,cppcoreguidelines-pro-bounds-array-to-pointer-decay,cppcoreguidelines-owning-memory,bugprone-easily-swappable-parameters)
