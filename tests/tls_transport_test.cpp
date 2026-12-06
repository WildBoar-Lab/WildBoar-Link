#include "tls_transport.h"
#include <cassert>
#include <esp_tls.h>
#include <mbedtls/x509.h>
#include <sys/time.h>

namespace {
constexpr uint32_t january2025 = 1735689600u;
esp_tls_t connection;
mbedtls_x509_crt intermediate{{2024, 1, 1, 0, 0, 0}, {2026, 1, 1, 0, 0, 0}, nullptr};
mbedtls_x509_crt leaf{{2024, 1, 1, 0, 0, 0}, {2026, 1, 1, 0, 0, 0}, &intermediate};
uint32_t flags;
int handshake = 1, tls_error;
bool no_peer = false, live = false;
}

extern "C" int link_test_settimeofday(const struct timeval* now, const struct timezone*)
    noexcept(noexcept(::link_test_settimeofday(now, nullptr))) {
    assert(now->tv_sec == january2025);
    return 0;
}

extern "C" esp_err_t esp_crt_bundle_attach(void*) { return 0; }

esp_tls_t* esp_tls_init() {
    assert(!live);
    live = true;
    connection = {};
    return &connection;
}

int esp_tls_conn_new_async(const char* host, int length, int port, const esp_tls_cfg_t* cfg, esp_tls_t*) {
    assert(length == 9 && !strcmp(host, "192.0.2.1") && port == 443);
    assert(cfg->non_block && cfg->timeout_ms == 1 && !cfg->skip_common_name);
    assert(cfg->crt_bundle_attach == esp_crt_bundle_attach && !strcmp(cfg->common_name, "lab.example"));
    return handshake;
}
ssize_t esp_tls_conn_read(esp_tls_t*, void*, size_t) { return ESP_TLS_ERR_SSL_WANT_READ; }
ssize_t esp_tls_conn_write(esp_tls_t*, const void*, size_t) { return ESP_TLS_ERR_SSL_WANT_WRITE; }
void esp_tls_conn_destroy(esp_tls_t*) { assert(live); live = false; }
uint32_t mbedtls_ssl_get_verify_result(const mbedtls_ssl_context*) { return flags; }
const mbedtls_x509_crt* mbedtls_ssl_get_peer_cert(const mbedtls_ssl_context*) {
    return no_peer ? nullptr : &leaf;
}
esp_err_t esp_tls_get_and_clear_last_error(void*, int* tls, int* verify) {
    *tls = tls_error;
    *verify = flags;
    return 0;
}

int main() {
    const uint8_t address[] = {192, 0, 2, 1};
    assert(tls_transport::start(address, 443, "lab.example", 0) == WBLP_DIAG_CLOCK);
    assert(tls_transport::start(address, 443, "", january2025) == WBLP_DIAG_UNAVAILABLE);
    assert(!live);
    assert(tls_transport::start(address, 443, "lab.example", january2025) == WBLP_DIAG_RUNNING);
    assert(tls_transport::poll() == WBLP_DIAG_OK);
    assert(tls_transport::read(nullptr, 0) == tls_transport::Retry);
    assert(tls_transport::write(nullptr, 0) == tls_transport::Retry);
    tls_transport::close();
    assert(!live);

    assert(tls_transport::start(address, 443, "lab.example", january2025) == WBLP_DIAG_RUNNING);
    intermediate.valid_to.year = 2024;
    assert(tls_transport::poll() == WBLP_DIAG_CERTIFICATE);
    intermediate.valid_to.year = 2026;
    leaf.valid_from.year = 2026;
    assert(tls_transport::poll() == WBLP_DIAG_CERTIFICATE);
    leaf.valid_from.year = 2024;
    no_peer = true;
    assert(tls_transport::poll() == WBLP_DIAG_CERTIFICATE);
    no_peer = false;
    flags = 4;
    assert(tls_transport::poll() == WBLP_DIAG_CERTIFICATE);
    flags = 0;
    handshake = -1;
    tls_error = MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
    assert(tls_transport::poll() == WBLP_DIAG_CERTIFICATE);
    tls_error = 0;
    assert(tls_transport::poll() == WBLP_DIAG_TLS_FAILED);
    tls_transport::close();
}
