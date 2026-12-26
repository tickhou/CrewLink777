#import <AppKit/AppKit.h>
#include "invite.hpp"

namespace crew {
bool copyInvitation(const string &text) {
    @autoreleasepool {
        NSPasteboard *pb = [NSPasteboard generalPasteboard];
        [pb clearContents];
        [pb setData:[NSData data] forType:@"org.nspasteboard.TransientType"];
        [pb setData:[NSData data] forType:@"org.nspasteboard.ConcealedType"];
        return [pb setString:[NSString stringWithUTF8String:text.c_str()] forType:NSPasteboardTypeString];
    }
}
string pasteInvitation() {
    @autoreleasepool {
        NSString *value = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
        if (!value || value.length > 65 || ![value canBeConvertedToEncoding:NSASCIIStringEncoding])
            return {};
        return string(value.UTF8String, value.length);
    }
}
} // namespace crew
