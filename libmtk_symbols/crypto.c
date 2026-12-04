#include <openssl/mem.h>

#undef CRYPTO_malloc
#undef CRYPTO_free

void CRYPTO_free(void *ptr) {
    OPENSSL_free(ptr);
}

void *CRYPTO_malloc(int size, const char *file, int line) {
    (void)file;
    (void)line;
    return size >= 0 ? OPENSSL_malloc((size_t)size) : NULL;
}

#ifdef CRYPTO_lock
#undef CRYPTO_lock
#endif

/* BoringSSL synchronizes its shared state internally. */
void CRYPTO_lock(int mode, int type, const char *file, int line) {
    (void)mode;
    (void)type;
    (void)file;
    (void)line;
}
