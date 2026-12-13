#include "obfusor.h"
#include "obfusor.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <thread>
#include <type_traits>
#include <utility>

#define CHECK(condition) do {                                                 \
    if (!(condition)) {                                                       \
        std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #condition); \
        std::abort();                                                         \
    }                                                                         \
} while (false)

template<class Stored, class C, std::size_t N>
void check_text(const Stored& stored, const C (&expected)[N]) {
    auto first = stored.open();
    const auto second = stored.open();
    using owner = decltype(first);
    static_assert(!std::is_copy_constructible<owner>::value, "no implicit copies");
    static_assert(!std::is_convertible<owner, const C*>::value, "no implicit borrow");
    static_assert(std::is_nothrow_move_constructible<owner>::value, "nothrow moves");
    static_assert(std::is_same<decltype(first.data()), const C*>::value, "preserve character type");
    CHECK(stored.size() == N - 1);
    CHECK(first.size() == stored.size());
    CHECK(first.data() != second.data());
    CHECK(first.data() == first.c_str());
    CHECK(std::memcmp(first.data(), expected, sizeof(expected)) == 0);
    CHECK(std::memcmp(second.data(), expected, sizeof(expected)) == 0);
    CHECK(stored.matches(expected, N - 1));
    CHECK(!stored.matches(expected, N));
    CHECK(stored.matches(nullptr, N - 1) == (N == 1));
    if (N > 1) {
        CHECK(!stored.matches(expected, N - 2));
        C modified[N]{};
        std::memcpy(modified, expected, sizeof(expected));
        modified[N - 2] = static_cast<C>(modified[N - 2] ^ 1);
        CHECK(!stored.matches(modified, N - 1));
    }
#if __cplusplus >= 201703L
    CHECK(first.view() == std::basic_string_view<C>(expected, N - 1));
#endif
    const auto moved = std::move(first);
    CHECK(std::memcmp(moved.data(), expected, sizeof(expected)) == 0);
    for (std::size_t i = 0; i < N; ++i) CHECK(first.data()[i] == C{});
}

#define TEXT(x) check_text(OBFUSOR_STORE(x), (x))
#define NUMBER(x) do {                                                      \
    auto number = OBFUSOR(x);                                               \
    static_assert(std::is_same<decltype(number), std::decay_t<decltype(x)>>::value, \
                  "preserve the scalar type");                              \
    CHECK(number == (x));                                                   \
} while (false)

struct corpus {
    char text[4098]{};
    constexpr corpus() {
        for (int i = 0; i < 4097; ++i) {
            text[i] = static_cast<char>((std::numeric_limits<char>::min)() + i % 256);
        }
    }
};

enum class status : signed char { paused = -78 };
enum class flag : bool { off, on };
enum class big : unsigned long long { value = 0xFFFFFFFFFFFFFFFEULL };

void test_numbers() {
    constexpr long local = -34;
    NUMBER(local);
    NUMBER(true);
    NUMBER(false);
    NUMBER(0);
    NUMBER(-1);
    NUMBER('z');
    NUMBER(L'\uAC00');
    NUMBER(u'\uD55C');
    NUMBER(U'\U0001F34A');
    NUMBER(static_cast<signed char>(-128));
    NUMBER(static_cast<unsigned char>(255));
    NUMBER((std::numeric_limits<short>::min)());
    NUMBER((std::numeric_limits<unsigned short>::max)());
    NUMBER((std::numeric_limits<int>::min)());
    NUMBER((std::numeric_limits<unsigned>::max)());
    NUMBER((std::numeric_limits<long>::min)());
    NUMBER((std::numeric_limits<long long>::min)());
    NUMBER((std::numeric_limits<long long>::max)());
    NUMBER((std::numeric_limits<unsigned long long>::max)());
    NUMBER(status::paused);
    NUMBER(flag::on);
    NUMBER(big::value);
#if defined(__cpp_lib_bit_cast) && __cpp_lib_bit_cast >= 201806L
    NUMBER(-3.125f);
    NUMBER(0.25);
    CHECK(std::bit_cast<std::uint64_t>(OBFUSOR(-0.0)) == 0x8000000000000000ULL);
    const auto nan = OBFUSOR(std::bit_cast<float>(std::uint32_t{0x7FC12345}));
    CHECK(std::bit_cast<std::uint32_t>(nan) == 0x7FC12345u);
#endif
}

void test_threads() {
    static const auto& shared = OBFUSOR_STORE("Overview / North");
    std::thread threads[8];
    for (auto& t : threads) {
        t = std::thread([] {
            for (int i = 0; i < 1000; ++i) {
                const auto label = shared.open();
                CHECK(std::strcmp(label.c_str(), "Overview / North") == 0);
                CHECK(shared.matches(label.data(), label.size()));
            }
        });
    }
    for (auto& t : threads) t.join();
}

int main() {
    TEXT("");
    TEXT("a");
    TEXT("1234567");
    TEXT("12345678");
    TEXT("123456789");
    TEXT("01234567" "89abcdef");
    TEXT("\0inside\0after\0");
    TEXT("\x80\xFF\x7F");
    TEXT(L"\u03A9\0\U0001F34A");
    TEXT(u"abcd");
    TEXT(u"\uAC00\U0001F31E\0end");
    TEXT(U"\U0001F31E\U0001F31F");
    TEXT(U"\0x\U0001F340");
    TEXT(u8"Grüße · 설정 · 🌱");
    static constexpr corpus all_bytes{};
    TEXT(all_bytes.text);
    test_numbers();
    test_threads();
}
