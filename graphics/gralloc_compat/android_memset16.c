#include <stddef.h>
#include <stdint.h>

/* The legacy libcutils ABI specifies the length in bytes. */
void android_memset16(uint16_t *destination, uint16_t value, size_t byte_count)
{
    const size_t count = byte_count / sizeof(*destination);

    for (size_t index = 0; index < count; ++index) {
        destination[index] = value;
    }
}
