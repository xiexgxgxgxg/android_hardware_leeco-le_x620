#include <openssl/ssl.h>

// The stock MTK A-GPS daemon still imports these OpenSSL 1.0 symbols.
// Keep the legacy call sites on TLS 1.2 without enabling SSLv3.
const SSL_METHOD *SSLv3_client_method(void) {
    return TLSv1_2_client_method();
}

const SSL_METHOD *SSLv3_server_method(void) {
    return TLSv1_2_server_method();
}

long SSL_ctrl(SSL *s, int cmd, long larg, void *parg) {
    (void)larg;
    (void)parg;
    switch (cmd) {
        case 8: { /* SSL_CTRL_GET_SESSION_REUSED */
            return SSL_session_reused(s);
        }
        default: break;
    }
    return -1;
}

long SSL_CTX_ctrl(SSL_CTX *ctx, int cmd, long larg, void *parg) {
    (void)parg;
    switch (cmd) {
        case 32: { /* SSL_CTRL_OPTIONS */
            return SSL_CTX_set_options(ctx, larg);
        }
        case 44: { /* SSL_CTRL_SET_SESS_CACHE_MODE */
            return SSL_CTX_set_session_cache_mode(ctx, larg);
        }
        default: break;
    }
    return -1;
}
