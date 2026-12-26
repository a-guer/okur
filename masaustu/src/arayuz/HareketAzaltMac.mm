// macOS'ta sistemin "Hareketi azalt" ayarı (Yardimci::hareketAzalt; tasarım §7.11: dönen simgeler durur).
// com.apple.universalaccess tercihleri yeni macOS'larda gizlilik korumalı olabildiği için AppKit'in kendi sorgusu kullanılır.

#import <AppKit/AppKit.h>

namespace kelam {

bool macHareketAzalt()
{
    @autoreleasepool {
        return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldReduceMotion];
    }
}

}  // namespace kelam
