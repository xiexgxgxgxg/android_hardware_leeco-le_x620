#include <new>
#include <string>

#include <ui/Fence.h>
#include <ui/GraphicBuffer.h>
#include <ui/GraphicBufferMapper.h>

extern "C" {

android::status_t _ZN7android19GraphicBufferMapper9lockYCbCrEPK13native_handleiRKNS_4RectEP13android_ycbcr(
        android::GraphicBufferMapper* mapper, buffer_handle_t handle, int usage,
        const android::Rect& bounds, android_ycbcr* ycbcr) {
    return mapper->lockYCbCr(handle, static_cast<uint32_t>(usage), bounds, ycbcr);
}

android::status_t _ZN7android19GraphicBufferMapper4lockEPK13native_handlejRKNS_4RectEPPv(
        android::GraphicBufferMapper* mapper, buffer_handle_t handle, uint32_t usage,
        const android::Rect& bounds, void** address) {
    return mapper->lock(handle, usage, bounds, address);
}

android::status_t _ZN7android19GraphicBufferMapper4lockEPK13native_handleiRKNS_4RectEPPv(
        android::GraphicBufferMapper* mapper, buffer_handle_t handle, int usage,
        const android::Rect& bounds, void** vaddr) {
    return mapper->lock(handle, static_cast<uint32_t>(usage), bounds, vaddr);
}

void _ZN7android13GraphicBufferC1Ejjij(void* instance, uint32_t width, uint32_t height,
                                      android::PixelFormat format, uint32_t usage) {
    new (instance) android::GraphicBuffer(width, height, format, usage, std::string("<Unknown>"));
}

void _ZN7android13GraphicBufferC1EjjijjP13native_handleb(
        void* instance, uint32_t width, uint32_t height, android::PixelFormat format,
        uint32_t usage, uint32_t stride, native_handle_t* handle, bool keepOwnership) {
    new (instance) android::GraphicBuffer(width, height, format, 1, usage, stride, handle,
                                          keepOwnership);
}

void _ZN7android13GraphicBufferC1EP19ANativeWindowBufferb(
        void* instance, ANativeWindowBuffer* buffer, bool keepOwnership) {
    new (instance) android::GraphicBuffer(
            buffer->width, buffer->height, buffer->format, 1,
            static_cast<uint32_t>(buffer->usage), buffer->stride,
            const_cast<native_handle_t*>(buffer->handle), keepOwnership);
}

android::status_t _ZN7android13GraphicBuffer4lockEjPPv(
        android::GraphicBuffer* buffer, uint32_t usage, void** address) {
    return buffer->lock(usage, address);
}

android::status_t _ZN7android5Fence4waitEj(android::Fence* fence, unsigned int timeout) {
    return fence->wait(static_cast<int>(timeout));
}

}
