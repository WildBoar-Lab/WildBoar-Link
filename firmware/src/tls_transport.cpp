#include "tls_transport.h"
#include <cstdio>
#include <esp_tls.h>
#include <mbedtls/x509.h>
#include <ctime>

// Arduino also ships a header with this basename for its separate CA loader.
extern "C" esp_err_t esp_crt_bundle_attach(void* config);
#include <sys/time.h>

namespace {
esp_tls_t* connection = nullptr;
esp_tls_cfg_t config{};
char host[WBLP_DIAG_NAME_MAX + 1], ip[16];
int port;
mbedtls_x509_time checkTime{};

ssize_t normalize(ssize_t result) {
    return result == ESP_TLS_ERR_SSL_WANT_READ || result == ESP_TLS_ERR_SSL_WANT_WRITE ?
               tls_transport::Retry : result < 0 ? -1 : result;
}

int compare(const mbedtls_x509_time& a, const mbedtls_x509_time& b) {
    const int left[] = {a.year, a.mon, a.day, a.hour, a.min, a.sec};
    const int right[] = {b.year, b.mon, b.day, b.hour, b.min, b.sec};
    for(unsigned i = 0; i < sizeof(left) / sizeof(left[0]); ++i) {
        if(left[i] != right[i]) return left[i] < right[i] ? -1 : 1;
    }
    return 0;
}

bool validPeer() {
    if(mbedtls_ssl_get_verify_result(&connection->ssl)) return false;
    const mbedtls_x509_crt* cert = mbedtls_ssl_get_peer_cert(&connection->ssl);
    if(!cert) return false;
    // The Arduino 2.0.17 SDK omits mbedTLS's calendar-based validity checks.
    for(; cert; cert = cert->next) {
        if(compare(checkTime, cert->valid_from) < 0 || compare(checkTime, cert->valid_to) > 0)
            return false;
    }
    return true;
}

uint8_t failure() {
    int tls_code = 0, flags = 0;
    const esp_err_t error = esp_tls_get_and_clear_last_error(connection->error_handle, &tls_code, &flags);
    if(flags || tls_code == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED ||
       tls_code == -MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) return WBLP_DIAG_CERTIFICATE;
    if(error == ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT) return WBLP_DIAG_TIMEOUT;
    return WBLP_DIAG_TLS_FAILED;
}
}

namespace tls_transport {
uint8_t start(const uint8_t* address, uint16_t destination, const char* name, uint32_t epoch) {
    if(connection) return WBLP_DIAG_RUNNING;
    // ESP-IDF 4.4 uses a signed 32-bit time_t on this target.
    if(epoch < 1704067200u || epoch > INT32_MAX) return WBLP_DIAG_CLOCK;
    const size_t length = strnlen(name, sizeof(host));
    if(!wblp_diag_valid_name((const uint8_t*)name, length)) return WBLP_DIAG_UNAVAILABLE;
    const timeval now = {(time_t)epoch, 0};
    struct tm utc{};
    if(!gmtime_r(&now.tv_sec, &utc) || settimeofday(&now, nullptr) != 0) return WBLP_DIAG_CLOCK;
    checkTime = {utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                 utc.tm_hour, utc.tm_min, utc.tm_sec};

    snprintf(ip, sizeof(ip), "%u.%u.%u.%u", address[0], address[1], address[2], address[3]);
    memcpy(host, name, length + 1);
    port = destination;
    config = {};
    config.non_block = true;
    // ESP-TLS 4.4 uses this timeout for each internal select, even in async mode.
    config.timeout_ms = 1;
    config.common_name = host;  // Certificate hostname and SNI, independent from the routed IPv4.
    config.skip_common_name = false;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    connection = esp_tls_init();
    return connection ? WBLP_DIAG_RUNNING : WBLP_DIAG_TLS_FAILED;
}

uint8_t poll() {
    if(!connection) return WBLP_DIAG_IDLE;
    if(connection->conn_state == ESP_TLS_CONNECTING && connection->sockfd >= 0) {
        // select mutates the SDK's descriptor sets on a timed-out connection poll.
        FD_ZERO(&connection->rset);
        FD_SET(connection->sockfd, &connection->rset);
        connection->wset = connection->rset;
    }
    const int result = esp_tls_conn_new_async(ip, strlen(ip), port, &config, connection);
    if(result == 1) {
#if defined(MBEDTLS_SSL_RENEGOTIATION)
        mbedtls_ssl_conf_renegotiation(&connection->conf, MBEDTLS_SSL_RENEGOTIATION_DISABLED);
#endif
        return validPeer() ? WBLP_DIAG_OK : WBLP_DIAG_CERTIFICATE;
    }
    if(result == 0) return WBLP_DIAG_RUNNING;
    return failure();
}

ssize_t write(const void* data, size_t size) {
    return connection ? normalize(esp_tls_conn_write(connection, data, size)) : -1;
}

ssize_t read(void* data, size_t size) {
    return connection ? normalize(esp_tls_conn_read(connection, data, size)) : -1;
}

void close() {
    if(connection) esp_tls_conn_destroy(connection);
    connection = nullptr;
}
}
