#pragma once
#include <sys/select.h>
#include <sys/types.h>
#include <stdint.h>

using esp_err_t = int;
constexpr int ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT = 9;
constexpr int ESP_TLS_CONNECTING = 1;
constexpr int ESP_TLS_ERR_SSL_WANT_READ = -0x6900;
constexpr int ESP_TLS_ERR_SSL_WANT_WRITE = -0x6880;
typedef struct { int unused; } mbedtls_ssl_context;
struct mbedtls_x509_crt;
struct esp_tls_t {
    int conn_state, sockfd;
    fd_set rset, wset;
    mbedtls_ssl_context ssl;
    void* error_handle;
};
struct esp_tls_cfg_t {
    bool non_block;
    int timeout_ms;
    const char* common_name;
    bool skip_common_name;
    esp_err_t (*crt_bundle_attach)(void*);
};

esp_tls_t* esp_tls_init();
int esp_tls_conn_new_async(const char*, int, int, const esp_tls_cfg_t*, esp_tls_t*);
ssize_t esp_tls_conn_read(esp_tls_t*, void*, size_t);
ssize_t esp_tls_conn_write(esp_tls_t*, const void*, size_t);
void esp_tls_conn_destroy(esp_tls_t*);
esp_err_t esp_tls_get_and_clear_last_error(void*, int*, int*);
uint32_t mbedtls_ssl_get_verify_result(const mbedtls_ssl_context*);
const mbedtls_x509_crt* mbedtls_ssl_get_peer_cert(const mbedtls_ssl_context*);
