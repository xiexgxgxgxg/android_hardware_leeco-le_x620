#include <gui/SurfaceComposerClient.h>
#include <gui/SurfaceControl.h>

extern "C" android::status_t _ZN7android14SurfaceControl8setLayerEi(
        android::SurfaceControl* control, int32_t layer) {
    if (control == nullptr) {
        return android::BAD_VALUE;
    }
    android::SurfaceComposerClient::Transaction transaction;
    transaction.setLayer(android::sp<android::SurfaceControl>(control), layer);
    return transaction.apply();
}

extern "C" android::status_t _ZN7android14SurfaceControl8setLayerEj(
        android::SurfaceControl* control, uint32_t layer) {
    return _ZN7android14SurfaceControl8setLayerEi(control, static_cast<int32_t>(layer));
}
