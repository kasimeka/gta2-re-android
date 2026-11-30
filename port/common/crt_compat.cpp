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
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <time.h>
#include <variant>
#include <vector>

#include "common/normalise_path.h"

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

constexpr auto NormalisesTo(std::string_view path, std::string_view expected) -> bool
{
    PathBuffer out{};
    const size_t length = NormalisePath(path, out);
    return std::string_view(out.data(), length) == expected && out[length] == '\0';
}
static_assert(NormalisesTo("data\\Bil.STY", "data/bil.sty"));
static_assert(NormalisesTo(R"(.\.\data\x)", "data/x"));
static_assert(NormalisesTo("./", "./"));
static_assert(NormalisesTo("C:\\GTAUDIO\\Bil.wav", "data/gtaudio/bil.wav"));
static_assert(NormalisesTo("c:/gtaudi", "c:/gtaudi"));

// MSVC wide printf: %s and %c take wide arguments and %S a narrow one, the reverse of C99; h makes %s and %c narrow,
// l and w make %S wide. Bounds of one conversion: every flag at most once, and no field wider than the buffers the
// game formats into.
constexpr size_t kMaxFlags = 5;
constexpr int kMaxFieldWidth = 1024;
// '%', the flags, "*.*", "ll", the conversion, NUL.
constexpr size_t kMaxNarrowSpec = 1 + kMaxFlags + 3 + 2 + 1 + 1;
constexpr size_t kMaxNumberChars = 512;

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

constexpr auto IsDigit(wchar_t c) -> bool
{
    return c >= L'0' && c <= L'9';
}

constexpr auto IsFlag(wchar_t c) -> bool
{
    return c == L'-' || c == L'+' || c == L' ' || c == L'#' || c == L'0';
}

constexpr auto ParseCount(const wchar_t* f) -> Parsed<std::optional<Count>>
{
    if (*f == L'*')
    {
        return {.value = FromArgument{}, .next = f + 1};
    }
    if (!IsDigit(*f))
    {
        return {.value = std::nullopt, .next = f};
    }
    int n = 0;
    for (; IsDigit(*f); ++f)
    {
        n = n * 10 + (*f - L'0');
        GTA2_ASSERT(n <= kMaxFieldWidth, "wide printf field wider than kMaxFieldWidth %d", kMaxFieldWidth);
    }
    return {.value = n, .next = f};
}

constexpr auto ParseLength(const wchar_t* f) -> Parsed<Length>
{
    switch (*f)
    {
    case L'h':
        return {.value = Length::Short, .next = f + 1};
    case L'l':
        return f[1] == L'l' ? Parsed<Length>{.value = Length::LongLong, .next = f + 2}
                            : Parsed<Length>{.value = Length::Long, .next = f + 1};
    case L'w':
        return {.value = Length::Long, .next = f + 1};
    default:
        return {.value = Length::Default, .next = f};
    }
}

// f points just past the '%'.
constexpr auto ParseDirective(const wchar_t* f) -> Parsed<Directive>
{
    std::array<char, kMaxFlags + 1> flags{};
    size_t flagCount = 0;
    for (; IsFlag(*f); ++f)
    {
        GTA2_ASSERT(flagCount < kMaxFlags, "wide printf directive with more than kMaxFlags %zu flags", kMaxFlags);
        flags[flagCount++] = static_cast<char>(*f);
    }
    const Parsed<std::optional<Count>> width = ParseCount(f);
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
constexpr auto NarrowSpec(const Directive& d, bool withPrecision) -> std::array<char, kMaxNarrowSpec>
{
    std::array<char, kMaxNarrowSpec> spec{};
    auto* it = spec.begin();
    *it++ = '%';
    it = std::ranges::copy(std::string_view(d.flags.data()), it).out;
    *it++ = '*';
    it = withPrecision ? std::ranges::copy(std::string_view(".*"), it).out : it;
    it = std::ranges::copy(kLengthSpec[static_cast<size_t>(d.length)], it).out;
    *it = static_cast<char>(d.conversion);
    return spec;
}

constexpr auto Widen(char c) -> wchar_t
{
    return static_cast<unsigned char>(c);
}

constexpr auto Widen(wchar_t c) -> wchar_t
{
    return c;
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

    void Put(wchar_t c)
    {
        GTA2_ASSERT(length_ + 1 < out_.size(), "wide printf output past its %zu-char buffer", out_.size());
        out_[length_++] = c;
    }

    void PutRepeated(wchar_t c, size_t count)
    {
        for (size_t i = 0; i < count; ++i)
        {
            Put(c);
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
void PutPadded(WideWriter& out, std::span<const Char> text, const Directive& d, int width)
{
    const bool left = width < 0 || std::string_view(d.flags.data()).contains('-');
    const auto field = static_cast<size_t>(std::abs(width));
    const size_t padding = field > text.size() ? field - text.size() : 0;
    out.PutRepeated(L' ', left ? 0 : padding);
    for (const Char c : text)
    {
        out.Put(Widen(c));
    }
    out.PutRepeated(L' ', left ? padding : 0);
}

template <typename T>
void PutNumber(WideWriter& out, const Directive& d, int width, std::optional<int> precision, T value)
{
    const std::array<char, kMaxNarrowSpec> spec = NarrowSpec(d, precision.has_value());
    std::array<char, kMaxNumberChars> text;
    const int n = precision ? snprintf(text.data(), text.size(), spec.data(), width, *precision, value)
                            : snprintf(text.data(), text.size(), spec.data(), width, value);
    GTA2_ASSERT(n >= 0 && static_cast<size_t>(n) < text.size(),
                "wide printf %s gave %d chars, past kMaxNumberChars %zu", spec.data(), n, kMaxNumberChars);
    for (const char c : std::span(text.data(), static_cast<size_t>(n)))
    {
        out.Put(Widen(c));
    }
}

auto ResolveCount(const Count& count, va_list& ap) -> int
{
    const int* literal = std::get_if<int>(&count);
    const int value = (literal != nullptr) ? *literal : va_arg(ap, int);
    GTA2_ASSERT(value >= -kMaxFieldWidth && value <= kMaxFieldWidth,
                "wide printf width or precision %d past kMaxFieldWidth %d", value, kMaxFieldWidth);
    return value;
}

// A negative precision from the arguments means none, as in printf.
auto ResolvePrecision(const std::optional<Count>& count, va_list& ap) -> std::optional<int>
{
    if (!count)
    {
        return std::nullopt;
    }
    const int precision = ResolveCount(*count, ap);
    return precision < 0 ? std::nullopt : std::optional(precision);
}

void PutDirective(WideWriter& out, const Directive& d, va_list& ap)
{
    const int width = ResolveCount(d.width, ap);
    const std::optional<int> precision = ResolvePrecision(d.precision, ap);
    switch (d.argument)
    {
    case Argument::Percent:
        out.Put(L'%');
        return;
    case Argument::WideChar:
    {
        const auto c = static_cast<wchar_t>(va_arg(ap, int));
        PutPadded(out, std::span(&c, 1), d, width);
        return;
    }
    case Argument::NarrowChar:
    {
        const char c = static_cast<char>(va_arg(ap, int));
        PutPadded(out, std::span(&c, 1), d, width);
        return;
    }
    case Argument::WideString:
    {
        const wchar_t* s = va_arg(ap, const wchar_t*);
        PutPadded(out, Prefix((s != nullptr) ? s : L"(null)", precision), d, width);
        return;
    }
    case Argument::NarrowString:
    {
        const char* s = va_arg(ap, const char*);
        PutPadded(out, Prefix((s != nullptr) ? s : "(null)", precision), d, width);
        return;
    }
    case Argument::Int:
        PutNumber(out, d, width, precision, va_arg(ap, int));
        return;
    case Argument::Long:
        PutNumber(out, d, width, precision, va_arg(ap, long));
        return;
    case Argument::LongLong:
        PutNumber(out, d, width, precision, va_arg(ap, long long));
        return;
    case Argument::Double:
        PutNumber(out, d, width, precision, va_arg(ap, double));
        return;
    case Argument::Pointer:
        GTA2_ASSERT(!precision, "wide printf %%p takes no precision");
        PutNumber(out, d, width, std::nullopt, va_arg(ap, void*));
        return;
    }
}
} // namespace

extern "C" {

auto gta2_wcslen(const wchar_t* s) -> size_t
{
    size_t n = 0;
    while (s[n] != 0u)
    {
        ++n;
    }
    return n;
}

auto gta2_wcscpy(wchar_t* d, const wchar_t* s) -> wchar_t*
{
    wchar_t* r = d;
    while ((*d++ = *s++) != 0u)
    {
    }
    return r;
}

auto gta2_wcsncpy(wchar_t* d, const wchar_t* s, size_t n) -> wchar_t*
{
    size_t i = 0;
    for (; i < n && (s[i] != 0u); ++i)
    {
        d[i] = s[i];
    }
    for (; i < n; ++i)
    {
        d[i] = 0;
    }
    return d;
}

auto gta2_wcscmp(const wchar_t* a, const wchar_t* b) -> int
{
    while ((*a != 0u) && *a == *b)
    {
        ++a;
        ++b;
    }
    return static_cast<int>(static_cast<unsigned short>(*a)) - static_cast<int>(static_cast<unsigned short>(*b));
}

auto gta2_wcstombs(char* d, const wchar_t* s, size_t n) -> size_t
{
    size_t i = 0;
    for (; s[i] != 0u; ++i)
    {
        if (d != nullptr)
        {
            if (i >= n)
            {
                return n;
            }
            d[i] = s[i] < 0x100 ? static_cast<char>(s[i]) : '?';
        }
    }
    if ((d != nullptr) && i < n)
    {
        d[i] = 0;
    }
    return i;
}

auto gta2_mbstowcs(wchar_t* d, const char* s, size_t n) -> size_t
{
    size_t i = 0;
    for (; s[i] != 0; ++i)
    {
        if (d != nullptr)
        {
            if (i >= n)
            {
                return n;
            }
            d[i] = static_cast<unsigned char>(s[i]);
        }
    }
    if ((d != nullptr) && i < n)
    {
        d[i] = 0;
    }
    return i;
}

auto gta2_vswprintf_bounded(wchar_t* buf, size_t capacity, const wchar_t* fmt, va_list ap) -> int
{
    WideWriter out({buf, capacity});
    va_list args;
    va_copy(args, ap);
    for (const wchar_t* f = fmt; *f != 0u;)
    {
        if (*f != L'%')
        {
            out.Put(*f++);
            continue;
        }
        const Parsed<Directive> directive = ParseDirective(f + 1);
        PutDirective(out, directive.value, args);
        f = directive.next;
    }
    va_end(args);
    return static_cast<int>(out.Finish());
}

auto gta2_itoa(int value, char* buf, int radix) -> char*
{
    GTA2_ASSERT(radix >= 2 && radix <= 36, "itoa radix %d outside 2..36", radix);
    if (radix == 10)
    {
        sprintf(buf, "%d", value);
        return buf;
    }
    const auto base = static_cast<unsigned>(radix);
    auto v = static_cast<unsigned>(value);
    char tmp[40];
    int n = 0;
    do
    {
        const unsigned d = v % base;
        tmp[n++] = static_cast<char>(d < 10 ? '0' + d : 'a' + d - 10);
        v /= base;
    } while (v != 0u);
    for (int i = 0; i < n; ++i)
    {
        buf[i] = tmp[n - 1 - i];
    }
    buf[n] = 0;
    return buf;
}

auto gta2_itow(int value, wchar_t* buf, int radix) -> wchar_t*
{
    char tmp[40];
    gta2_itoa(value, tmp, radix);
    int i = 0;
    for (; tmp[i] != 0; ++i)
    {
        buf[i] = static_cast<unsigned char>(tmp[i]);
    }
    buf[i] = 0;
    return buf;
}

auto gta2_strupr(char* s) -> char*
{
    for (char* p = s; *p != 0; ++p)
    {
        *p = static_cast<char>(toupper(static_cast<unsigned char>(*p)));
    }
    return s;
}

auto gta2_fopen(const char* path, const char* mode) -> FILE*
{
    PathBuffer norm;
    NormalisePath(path, norm);
    FILE* f = fopen(norm.data(), mode);
    if (f == nullptr)
    {
        fprintf(stderr, "fopen(\"%s\" -> \"%s\", \"%s\"): %s\n", path, norm.data(), mode, strerror(errno));
    }
    return f;
}

auto gta2_fclose(FILE* f) -> int
{
    return fclose(f);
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
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (static_cast<double>(ts.tv_sec) * 1000.0) + (static_cast<double>(ts.tv_nsec) * 1e-6);
}

} // extern "C"

// Called by winmain.cpp; cppcheck mistakes it for unused because MSVC's _stat is also a struct.
// cppcheck-suppress unusedFunction
auto _stat(const char* path, struct _stat* st) -> int
{
    PathBuffer norm;
    NormalisePath(path, norm);
    return stat(norm.data(), st);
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

void FillFindData(const FindState& fs, const std::string& name, _finddata_t* data)
{
    memset(data, 0, sizeof(*data));
    strncpy(data->name, name.c_str(), sizeof(data->name) - 1);
    struct stat st;
    const std::string full = fs.dir.empty() ? name : fs.dir + "/" + name;
    if (stat(full.c_str(), &st) == 0)
    {
        data->size = static_cast<unsigned long>(st.st_size);
        data->time_write = st.st_mtime;
        data->attrib = S_ISDIR(st.st_mode) ? _A_SUBDIR : _A_NORMAL;
    }
}
} // namespace

extern "C" auto _findfirst(const char* pattern, struct _finddata_t* data) -> intptr_t
{
    PathBuffer buffer;
    const std::string_view norm(buffer.data(), NormalisePath(pattern, buffer));
    auto* fs = new FindState();
    const size_t slash = norm.rfind('/');
    fs->dir = slash == std::string_view::npos ? std::string_view{} : norm.substr(0, slash);
    const char* mask = slash == std::string_view::npos ? buffer.data() : buffer.data() + slash + 1;
    if (DIR* d = opendir(fs->dir.empty() ? "." : fs->dir.c_str()))
    {
        while (dirent* e = readdir(d))
        {
            if ((strcmp(e->d_name, ".") != 0) && (strcmp(e->d_name, "..") != 0) && fnmatch(mask, e->d_name, 0) == 0)
            {
                fs->names.emplace_back(e->d_name);
            }
        }
        closedir(d);
    }
    if (fs->names.empty())
    {
        delete fs;
        return -1;
    }
    FillFindData(*fs, fs->names[fs->next++], data);
    return reinterpret_cast<intptr_t>(fs);
}

extern "C" auto _findnext(intptr_t handle, struct _finddata_t* data) -> int
{
    auto* fs = reinterpret_cast<FindState*>(handle);
    if ((fs == nullptr) || fs->next >= fs->names.size())
    {
        return -1;
    }
    FillFindData(*fs, fs->names[fs->next++], data);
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
