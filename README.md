# Obfusor

Copy **[obfusor.h](obfusor.h)** into a C++14 or newer project. Only constants wrapped with an Obfusor macro change. The header needs no extra build step, library installation, or special include order. It leaves language keywords alone.

Try the [C++ example](examples/demo.cpp) or the [Apple Objective-C++ example](examples/demo.mm). Neither the examples nor the tests need to ship with your app.

Obfusor makes selected text less obvious in a compiled application. The executable still contains enough information to recover every value. Keep private keys, passwords, and privileged service credentials out of client code. See [MITRE CWE-798](https://cwe.mitre.org/data/definitions/798.html).

## C++

```cpp
#include "obfusor.h"
#include <cstdio>

int main() {
    const auto title = OBFUSOR("Project settings");
    const auto interval = OBFUSOR(2500u);
    std::printf("%s (%u ms)\n", title.c_str(), interval);
}
```

**Keep the owner alive while using the text.** The compiler rejects `OBFUSOR("x").c_str()` because that pointer would come from a temporary. A pointer or view taken from a named owner expires when that owner leaves scope. Moving the owner clears its previous buffer. Use an owning copy if an API saves the text for later.

| Expression | Result |
| --- | --- |
| `OBFUSOR("a\0b")` | A move-only owner with `.size() == 3`, plus a trailing zero |
| `title.data()`, `title.c_str()` | Read-only pointers to the owner's buffer |
| `title.view()` | A length-aware string view in C++17 and newer |
| `OBFUSOR(42u)`, `OBFUSOR(true)`, `OBFUSOR(Mode::small)` | A runtime value of the original type |
| `OBFUSOR(1.25f)` | A floating-point value on C++20 libraries with `std::bit_cast` |
| `OBFUSOR_STORE("compact")` | A reference to immutable encoded storage, reusable across threads |

You can compare a string without opening a full text buffer. This example accepts an exact span with no requirement for a terminator in the input.

```cpp
bool is_compact(const char* input, std::size_t length) {
    const auto& option = OBFUSOR_STORE("compact");
    return option.matches(input, length);
}
```

`.matches()` may return early. Use it for ordinary app text. It accepts a null pointer only for an empty span matched to empty text. For repeated access, `auto text = option.open();` gives each caller its own buffer.

Inputs can be string literals, null-terminated `static constexpr` character arrays, or compile-time scalars. C++14 supports `char`, `wchar_t`, `char16_t`, `char32_t`, integers up to 64 bits, booleans, and enums. C++20 adds `char8_t` with compiler support and `float` and `double` with `std::bit_cast`. Sizes count code units, excluding only the final terminator. Values are decoded at runtime and cannot be used as constant expressions.

## Apple Objective-C++

Use a **.mm** source file, enable C++14 or newer in the target, and link Foundation. Pass a UTF-8 C++ string literal **without** an `@` prefix.

```objc
#import <Foundation/Foundation.h>
#include "obfusor.h"

NSString* settingsTitle() {
    return OBFUSOR_NS(u8"Project settings · 설정");
}
```

`OBFUSOR_NS` builds an independent [NSString from bytes and length](https://developer.apple.com/documentation/foundation/nsstring/init(bytes:length:encoding:)). Embedded zeros survive. Invalid UTF-8 can return `nil`. The result follows normal Foundation ownership, including autorelease in non-ARC files. Define `OBFUSOR_NO_FOUNDATION` before inclusion to use just the C++ interface in an Apple Objective-C++ file.

## Build behavior and limits

- A `static constexpr` initializer packs code units into 64-bit words and masks each word using a [SplitMix64](https://prng.di.unimi.it/splitmix.c) mixer. The input, source line, and public `OBFUSOR_SEED` determine the encoding. Equal inputs on the same line can share an encoding.
- For reproducible variation between releases, set a numeric build ID such as `-DOBFUSOR_SEED=20261213ULL` consistently across the target. The default is fixed. The seed provides no confidentiality.
- The C++ owner uses inline storage and overwrites its own buffer on destruction. It cannot erase copies in registers, logs, containers, or Foundation objects. Use short-lived local owners. Large literals increase compilation work and stack use.
- A compiler may still emit readable bytes, especially if another call site uses the same unwrapped literal. Check the actual release artifact and its resources. This header does not transform program logic, prevent modification, or authenticate a user.

## Run the examples and checks

```sh
c++ -std=c++14 -O2 -I. examples/demo.cpp -o /tmp/obfusor-demo
/tmp/obfusor-demo compact

# Apple Objective-C++
clang++ -std=c++14 -O2 -fobjc-arc -I. examples/demo.mm -framework Foundation -o /tmp/obfusor-objc
/tmp/obfusor-objc

# Development checks only. Python 3 and a Clang or GCC driver are required.
python3 tests/run.py
python3 tests/run.py --cxx clang++ --full --lto --sanitize
```

The runner copies only the header to a temporary include directory. It checks round trips, ownership, concurrent reads, multiple translation units, invalid uses, and compiled output against an unwrapped control. On macOS with Clang it also runs Objective-C++ with ARC on and off. The full suite adds C++17, C++20, C++23 and extra optimization settings. Sanitizers and link-time optimization are optional and require toolchain support.
