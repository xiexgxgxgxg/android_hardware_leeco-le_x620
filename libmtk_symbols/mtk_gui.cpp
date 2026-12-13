#include <dlfcn.h>
#include <new>

#include <gui/BufferItemConsumer.h>
#include <gui/SurfaceComposerClient.h>
#include <gui/SurfaceControl.h>
#include <utils/Thread.h>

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

extern "C" void _ZN7android11BufferQueue17createBufferQueueEPNS_2spINS_22IGraphicBufferProducerEEEPNS1_INS_22IGraphicBufferConsumerEEERKNS1_INS_19IGraphicBufferAllocEEE(
        android::sp<android::IGraphicBufferProducer>* producer,
        android::sp<android::IGraphicBufferConsumer>* consumer, const void*) {
    android::BufferQueue::createBufferQueue(producer, consumer);
}

extern "C" void _ZN7android18BufferItemConsumerC1ERKNS_2spINS_22IGraphicBufferConsumerEEEjib(
        void* instance, const android::sp<android::IGraphicBufferConsumer>& consumer,
        uint32_t usage, int count, bool controlledByApp) {
    new (instance) android::BufferItemConsumer(consumer, usage, count, controlledByApp);
}

extern "C" void _ZN7android18BufferItemConsumer7setNameERKNS_7String8E(
        android::BufferItemConsumer* consumer, const android::String8& name) {
    consumer->setName(name);
}

extern "C" android::status_t x620_camera_thread_run(
        android::Thread* thread, const char* name, int32_t priority, size_t stackSize) {
    using Run = android::status_t (*)(android::Thread*, const char*, int32_t, size_t);
    // libutils may already precede this shim when the camera HAL loads it
    // via DT_NEEDED. Resolve the implementation in libutils itself.
    static void* const utils = dlopen("libutils.so", RTLD_NOW | RTLD_LOCAL);
    static const auto run = utils ? reinterpret_cast<Run>(
            dlsym(utils, "_ZN7android6Thread3runEPKcij")) : nullptr;
    return run ? run(thread, name ? name : "MtkCamera", priority, stackSize) : android::NO_INIT;
}
