// SPDX-License-Identifier: Apache-2.0

#include <ui/Region.h>
#include <utils/Vector.h>

namespace android {

// Stock Mali inlines Region bounds reads using the old Vector<Rect> layout.
// Export this ABI only to binaries that import the renamed symbols.
class OldReg {
public:
    OldReg();
    ~OldReg();
    void clear();
    void set(int32_t width, int32_t height);
    OldReg& orSelf(const Rect& rect);
    OldReg& subtractSelf(const Rect& rect);
    const Rect* getArray(size_t* count) const;

private:
    Region toRegion() const;
    void assign(const Region& region);

    // For complex regions the last entry is the bounding rectangle.
    Vector<Rect> mStorage;
};

OldReg::OldReg() {
    clear();
}

OldReg::~OldReg() = default;

void OldReg::clear() {
    set(0, 0);
}

void OldReg::set(int32_t width, int32_t height) {
    mStorage.clear();
    mStorage.add(Rect(width, height));
}

Region OldReg::toRegion() const {
    if (mStorage.isEmpty()) {
        return Region();
    }

    const size_t boundsIndex = mStorage.size() - 1;
    Region region(mStorage[boundsIndex]);
    for (size_t index = 0; index < boundsIndex; ++index) {
        const Rect& rect = mStorage[index];
        region.addRectUnchecked(rect.left, rect.top, rect.right, rect.bottom);
    }
    return region;
}

void OldReg::assign(const Region& region) {
    size_t count;
    const Rect* rects = region.getArray(&count);

    mStorage.clear();
    mStorage.setCapacity(count + (count > 1));
    for (size_t index = 0; index < count; ++index) {
        mStorage.add(rects[index]);
    }
    if (count != 1) {
        mStorage.add(count ? region.getBounds() : Rect(0, 0));
    }
}

OldReg& OldReg::orSelf(const Rect& rect) {
    Region region = toRegion();
    region.orSelf(rect);
    assign(region);
    return *this;
}

OldReg& OldReg::subtractSelf(const Rect& rect) {
    Region region = toRegion();
    region.subtractSelf(rect);
    assign(region);
    return *this;
}

const Rect* OldReg::getArray(size_t* count) const {
    const size_t size = mStorage.size();
    if (count) {
        *count = size > 1 ? size - 1 : size;
    }
    return mStorage.array();
}

} // namespace android
