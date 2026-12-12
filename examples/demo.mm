#import <Foundation/Foundation.h>
#include "obfusor.h"

#include <cstdio>

int main() {
    @autoreleasepool {
        NSString* title = OBFUSOR_NS(u8"Project settings · 설정");
        if (!title) return 1;
        std::puts(title.UTF8String);
    }
    return 0;
}
