#include <gui/SurfaceComposerClient.h>

namespace android {

// Android 6 used an integer index. X620 has one internal panel.
sp<IBinder> legacyBuiltInDisplay(int id)
        __asm__("_ZN7android21SurfaceComposerClient17getBuiltInDisplayEi");

sp<IBinder> legacyBuiltInDisplay(int id) {
    if (id != 0) return nullptr;
    return SurfaceComposerClient::getInternalDisplayToken();
}

}  // namespace android
