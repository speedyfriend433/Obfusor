#include "obfusor.h"
#include <cstdio>

int main() {
    @autoreleasepool {
        NSString* title = OBFUSOR_NS(u8"Foundation sample 4fc6198e · 설정");
        NSString* embedded = OBFUSOR_NS("a\0b");
        if (!title || embedded.length != 3 || [embedded characterAtIndex:1] != 0 ||
            [embedded characterAtIndex:2] != 'b') return 1;
        NSString* empty = OBFUSOR_NS("");
        if (!empty || empty.length != 0 || OBFUSOR_NS("\xFF") != nil) return 2;
        std::puts(title.UTF8String);
    }
    return 0;
}
