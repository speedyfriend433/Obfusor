// Obfusor | C++14 and Objective-C++ | copy this file into your project.
//
//   auto title = OBFUSOR("Project settings");
//   std::puts(title.c_str());           // Keep title alive during use.
//   auto timeout_ms = OBFUSOR(2500u);
//   NSString* label = OBFUSOR_NS("Project settings");  // Apple .mm
//
// Only marked constants are encoded. Anyone with the executable can recover
// them. Keep credentials and private keys outside the application.

#ifndef OBFUSOR_H_INCLUDED
#define OBFUSOR_H_INCLUDED

#if defined(_MSVC_LANG)
#  define OBFUSOR_DETAIL_CPP _MSVC_LANG
#elif defined(__cplusplus)
#  define OBFUSOR_DETAIL_CPP __cplusplus
#else
#  define OBFUSOR_DETAIL_CPP 0
#endif

#if OBFUSOR_DETAIL_CPP < 201402L
#  error "obfusor.h requires C++14 or newer (use .mm for Objective-C++)."
#else

#include <climits>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#if OBFUSOR_DETAIL_CPP >= 201703L
#  include <string_view>
#  define OBFUSOR_DETAIL_NODISCARD [[nodiscard]]
#else
#  define OBFUSOR_DETAIL_NODISCARD
#endif
#if OBFUSOR_DETAIL_CPP >= 202002L
#  include <bit>
#endif

#if defined(__has_cpp_attribute)
#  if __has_cpp_attribute(clang::lifetimebound)
#    define OBFUSOR_DETAIL_BORROW [[clang::lifetimebound]]
#  endif
#endif
#ifndef OBFUSOR_DETAIL_BORROW
#  define OBFUSOR_DETAIL_BORROW
#endif

// Optional project-wide, reproducible variation. This is a public build ID.
#ifndef OBFUSOR_SEED
#  define OBFUSOR_SEED 0x8A9F1D35C26B407EULL
#endif

namespace obfusor {
namespace detail {

using word = std::uint64_t;
static_assert(CHAR_BIT == 8, "Obfusor requires 8-bit bytes.");

// SplitMix64 finalizer. All overflow here is intentional unsigned arithmetic.
constexpr word mix(word x) noexcept {
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

constexpr word mask(word tag, std::size_t index) noexcept {
    return mix(tag + 0x9E3779B97F4A7C15ULL * (index + 1));
}

// Read the encoded word at runtime so optimizers have less opportunity to
// reconstruct the original literal in read-only data. Check shipping builds.
inline word read_word(const volatile word& value) noexcept {
    return value;
}

// Reconstruct negative signed values without an out-of-range signed cast.
template<class T>
constexpr T from_bits(word bits) noexcept {
    using U = std::make_unsigned_t<T>;
    const auto u = static_cast<U>(bits);
    if (std::is_signed<T>::value && u > static_cast<U>((std::numeric_limits<T>::max)())) {
        return static_cast<T>(-1 - static_cast<std::int64_t>((std::numeric_limits<U>::max)() - u));
    }
    return static_cast<T>(u);
}

template<class T, class = void>
struct scalar {
    static_assert(std::is_integral<T>::value && sizeof(T) <= sizeof(word),
                  "Use an integer up to 64 bits, enum, or string literal. "
                  "float and double require C++20 std::bit_cast.");
    static constexpr word pack(T x) noexcept { return static_cast<word>(x); }
    static T unpack(word bits) noexcept { return from_bits<T>(bits); }
};

template<>
struct scalar<bool> {
    static constexpr word pack(bool x) noexcept { return x ? 1 : 0; }
    static bool unpack(word bits) noexcept { return bits != 0; }
};

template<class T>
struct scalar<T, std::enable_if_t<std::is_enum<T>::value>> {
    using base = std::underlying_type_t<T>;
    static constexpr word pack(T x) noexcept { return scalar<base>::pack(static_cast<base>(x)); }
    static T unpack(word bits) noexcept { return static_cast<T>(scalar<base>::unpack(bits)); }
};

#if defined(__cpp_lib_bit_cast) && __cpp_lib_bit_cast >= 201806L
template<class T>
struct scalar<T, std::enable_if_t<std::is_same<T, float>::value || std::is_same<T, double>::value>> {
    using bits_type = std::conditional_t<sizeof(T) == 4, std::uint32_t, word>;
    static constexpr word pack(T x) noexcept { return std::bit_cast<bits_type>(x); }
    static T unpack(word bits) noexcept { return std::bit_cast<T>(static_cast<bits_type>(bits)); }
};
#endif

template<class T>
class encoded_number {
    word tag_;
    word data_;

public:
    constexpr encoded_number(T value, word site) noexcept
        : tag_(mix(site ^ scalar<T>::pack(value))),
          data_(scalar<T>::pack(value) ^ mask(tag_, 0)) {}

    OBFUSOR_DETAIL_NODISCARD T open() const noexcept {
        return scalar<T>::unpack(read_word(data_) ^ mask(tag_, 0));
    }
};

template<class Char, std::size_t N>
class encoded_text;

} // namespace detail

// Each open owns a separate, null-terminated buffer. Pointers and views can
// only be borrowed from a named owner. No shared plaintext cache is used.
template<class Char, std::size_t N>
class scoped_text {
    friend class detail::encoded_text<Char, N>;
    Char buffer_[N]{};
    scoped_text() noexcept = default;

    void wipe() noexcept {
        volatile Char* p = buffer_;
        for (std::size_t i = 0; i < N; ++i) p[i] = Char{};
    }

public:
    scoped_text(const scoped_text&) = delete;
    scoped_text& operator=(const scoped_text&) = delete;
    scoped_text& operator=(scoped_text&&) = delete;

    scoped_text(scoped_text&& other) noexcept {
        for (std::size_t i = 0; i < N; ++i) buffer_[i] = other.buffer_[i];
        other.wipe();
    }

    ~scoped_text() noexcept { wipe(); }

    constexpr std::size_t size() const noexcept { return N - 1; }
    const Char* data() const & noexcept OBFUSOR_DETAIL_BORROW { return buffer_; }
    const Char* data() const && = delete;
    const Char* c_str() const & noexcept OBFUSOR_DETAIL_BORROW { return buffer_; }
    const Char* c_str() const && = delete;
#if OBFUSOR_DETAIL_CPP >= 201703L
    std::basic_string_view<Char> view() const & noexcept OBFUSOR_DETAIL_BORROW {
        return {buffer_, size()};
    }
    std::basic_string_view<Char> view() const && = delete;
#endif
};

namespace detail {

template<class Char, std::size_t N>
class encoded_text {
    static_assert(std::is_same<Char, char>::value || std::is_same<Char, wchar_t>::value ||
                  std::is_same<Char, char16_t>::value || std::is_same<Char, char32_t>::value
#if defined(__cpp_char8_t)
                  || std::is_same<Char, char8_t>::value
#endif
                  , "Expected a character string literal.");
    using unit = std::make_unsigned_t<Char>;
    static constexpr std::size_t width = sizeof(Char) * CHAR_BIT;
    static constexpr std::size_t lanes = sizeof(word) / sizeof(Char);
    static constexpr std::size_t count = N == 1 ? 1 : 1 + (N - 2) / lanes;
    word tag_;
    word blocks_[count];

    // Explicit shifts keep packing independent of byte order and alignment.
    static constexpr word pack(const Char* text, std::size_t start) noexcept {
        word block = 0;
        for (std::size_t j = 0; j < lanes && start + j < N - 1; ++j) {
            const auto bits = static_cast<unit>(text[start + j]);
            block |= static_cast<word>(bits) << (j * width);
        }
        return block;
    }

    word decode(std::size_t i) const noexcept {
        return read_word(blocks_[i]) ^ mask(tag_, i);
    }

public:
    constexpr encoded_text(const Char (&text)[N], word site) noexcept
        : tag_(mix(site ^ N ^ (width << 16))), blocks_{} {
        for (std::size_t i = 0; i < count; ++i) {
            blocks_[i] = pack(text, i * lanes);
            tag_ = mix(tag_ ^ blocks_[i]);
        }
        for (std::size_t i = 0; i < count; ++i) blocks_[i] ^= mask(tag_, i);
    }

    constexpr std::size_t size() const noexcept { return N - 1; }

    OBFUSOR_DETAIL_NODISCARD scoped_text<Char, N> open() const noexcept {
        scoped_text<Char, N> result;
        for (std::size_t i = 0; i < count; ++i) {
            const word block = decode(i);
            for (std::size_t j = 0; j < lanes && i * lanes + j < size(); ++j) {
                result.buffer_[i * lanes + j] = from_bits<Char>(block >> (j * width));
            }
        }
        return result;
    }

    // Compare an exact span, including any embedded zeros, one block at a time.
    // This is an ordinary string comparison and may exit early.
    OBFUSOR_DETAIL_NODISCARD bool matches(const Char* input, std::size_t length) const noexcept {
        if (length != size()) return false;
        if (length == 0) return true;
        if (!input) return false;
        for (std::size_t i = 0; i < count; ++i) {
            if (pack(input, i * lanes) != decode(i)) return false;
        }
        return true;
    }
};

template<class T, std::enable_if_t<!std::is_pointer<T>::value, int> = 0>
constexpr bool terminated(T) noexcept { return true; }

template<class Char, std::size_t N>
constexpr bool terminated(const Char (&text)[N]) noexcept { return text[N - 1] == Char{}; }

template<class T, std::enable_if_t<!std::is_pointer<T>::value, int> = 0>
constexpr encoded_number<T> encode(T value, word site) noexcept {
    return {value, site};
}

template<class Char, std::size_t N>
constexpr encoded_text<Char, N> encode(const Char (&text)[N], word site) noexcept {
    return {text, site};
}

} // namespace detail
} // namespace obfusor

// The constexpr initializer enforces compile-time encoding even in C++14.
// Avoid timestamps and include-order-dependent counters in shared headers.
#define OBFUSOR_STORE(value)                                                        \
    ([]() noexcept -> const auto& {                                                 \
        static_assert(::obfusor::detail::terminated((value)),                        \
                      "Obfusor requires a null-terminated character array.");       \
        static constexpr auto obfusor_stored_value_ = ::obfusor::detail::encode(    \
            (value), static_cast<::obfusor::detail::word>(OBFUSOR_SEED) ^ __LINE__); \
        return obfusor_stored_value_;                                               \
    }())

#define OBFUSOR(value) (OBFUSOR_STORE(value).open())

#if defined(__APPLE__) && defined(__OBJC__) && defined(__clang__) && !defined(OBFUSOR_NO_FOUNDATION)
#  if __has_include(<Foundation/NSString.h>)
#    import <Foundation/NSString.h>

namespace obfusor {
namespace detail {

// Foundation makes its own copy. Supply a UTF-8 literal without an @ prefix.
template<class Char, std::size_t N>
static NSString* make_ns_string(const encoded_text<Char, N>& stored) {
    static_assert(sizeof(Char) == 1, "OBFUSOR_NS expects UTF-8 text.");
    const auto text = stored.open();
    NSString* result = [[NSString alloc] initWithBytes:text.data()
                                               length:text.size()
                                             encoding:NSUTF8StringEncoding];
#    if __has_feature(objc_arc)
    return result;
#    else
    return [result autorelease];
#    endif
}

} // namespace detail
} // namespace obfusor

#    define OBFUSOR_NS(value) (::obfusor::detail::make_ns_string(OBFUSOR_STORE(value)))
#  endif
#endif

#undef OBFUSOR_DETAIL_BORROW
#undef OBFUSOR_DETAIL_NODISCARD
#endif // C++14
#undef OBFUSOR_DETAIL_CPP
#endif // OBFUSOR_H_INCLUDED
