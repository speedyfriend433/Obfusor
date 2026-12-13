#include "obfusor.h"

#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
    const auto title = OBFUSOR("Project settings");
    const auto refresh_ms = OBFUSOR(2500u);
    std::printf("%s (%u ms)\n", title.c_str(), refresh_ms);

    const auto& compact = OBFUSOR_STORE("compact");
    if (argc > 1 && compact.matches(argv[1], std::strlen(argv[1]))) {
        const auto mode = compact.open();
        std::puts(mode.c_str());
    }
}
