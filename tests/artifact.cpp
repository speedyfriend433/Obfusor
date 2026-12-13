// Build the same fixture with and without wrapping. The runner checks raw
// output and scans both executables, including the UTF-16 and UTF-32 bytes.
#include "obfusor.h"
#include <cstdio>

#if defined(PLAIN_CONTROL)
#  define EMIT(literal) std::fwrite(literal, sizeof((literal)[0]), \
                                    sizeof(literal) / sizeof((literal)[0]) - 1, stdout)
#else
#  define EMIT(literal) do {                                      \
    const auto text = OBFUSOR(literal);                           \
    std::fwrite(text.data(), sizeof(*text.data()), text.size(), stdout); \
} while (false)
#endif

int main() {
    EMIT("Obfusor plain-text probe 9b77d0ef");
    std::putchar('\n');
    EMIT(u8"Obfusor UTF-8 probe 614f7caa 설정");
    std::putchar('\n');
    EMIT(u"Obfusor UTF-16 probe 41e27cc8");
    std::putchar('\n');
    EMIT(U"Obfusor UTF-32 probe e393eb73");
    std::putchar('\n');
    EMIT(L"Obfusor wide probe 02633b61");
    std::putchar('\n');
#if defined(PLAIN_CONTROL)
    static constexpr std::uint64_t number = 0x67DEB28443C18621ULL;
#else
    const auto number = OBFUSOR(0x67DEB28443C18621ULL);
#endif
    std::fwrite(&number, sizeof(number), 1, stdout);
    return std::ferror(stdout) ? 1 : 0;
}
