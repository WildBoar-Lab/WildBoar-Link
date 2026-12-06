#include "../flipper/network/net_view.h"
#include <assert.h>

void canvas_clear(Canvas* c) { (void)c; }
void canvas_set_font(Canvas* c, Font f) { (void)c; (void)f; }
void canvas_set_color(Canvas* c, Color v) { (void)c; (void)v; }
void canvas_draw_str(Canvas* c, int x, int y, const char* s) { (void)c; (void)x; (void)y; (void)s; }
void canvas_draw_box(Canvas* c, int x, int y, size_t w, size_t h) {
    (void)c; (void)x; (void)y; (void)w; (void)h;
}
size_t canvas_string_width(Canvas* c, const char* s) { (void)c; return strlen(s); }
uint32_t furi_hal_rtc_get_timestamp(void) { return 1735689600u; }

static void test_manual_get(void) {
    NetView net = {0};
    net.screen = NetStatus;
    net.diagnostics = DiagResult;
    net.https_supported = true;
    net.hostname_len = 11;
    memcpy(net.hostname, "lab.example", net.hostname_len);
    const uint8_t endpoint[] = {192, 0, 2, 1, 187, 1};
    memcpy(net.endpoint, endpoint, sizeof(endpoint));
    memcpy(net.resolved, endpoint, sizeof(net.resolved));
    net.result[0] = WBLP_DIAG_HTTPS;
    net.result[1] = WBLP_DIAG_OK;

    assert(net_view_input(&net, InputKeyLeft) == 0);
    net.get_supported = true;
    net.result[1] = WBLP_DIAG_CERTIFICATE;
    assert(net_view_input(&net, InputKeyLeft) == 0);
    net.result[1] = WBLP_DIAG_OK;
    assert(net_view_input(&net, InputKeyLeft) == WBLP_NET_HTTPS_GET);
    assert(net.get_result && net.result[1] == WBLP_DIAG_RUNNING);
    assert(net_view_input(&net, InputKeyLeft) == 0);
    net.result[1] = WBLP_DIAG_OK;
    assert(net_view_input(&net, InputKeyDown) == 0 && net.profiles.pending == ProfileNoOp);
}

static void test_saved_wifi_choice(void) {
    NetView net = {.screen = NetSaved, .password_len = 8, .password = "password"};
    assert(net_view_input(&net, InputKeyOk) == WBLP_NET_CONNECT);
    assert(net.screen == NetStatus && net.password_len == 8);
    net.screen = NetSaved;
    assert(net_view_input(&net, InputKeyUp) == 0 && net.screen == NetEdit);
    assert(!net.password_len && !net.password[0]);
}

static void test_forget_wifi_choice(void) {
    NetView net = {.screen = NetSaved, .password_len = 8, .password = "password"};
    assert(net_view_input(&net, InputKeyRight) == 0 && net.screen == NetForgetConfirm);
    assert(net_view_input(&net, InputKeyBack) == 0 && net.screen == NetSaved);
    assert(net.password_len == 8);
    assert(net_view_input(&net, InputKeyRight) == 0 && net.screen == NetForgetConfirm);
    assert(net_view_input(&net, InputKeyOk) == 0 && net.screen == NetForgetPending);
    assert(!net.password_len);
    for(size_t i = 0; i < sizeof(net.password); ++i) assert(!net.password[i]);

    net.screen = NetForgetError;
    assert(net_view_input(&net, InputKeyOk) == 0 && net.screen == NetForgetPending);
    net.screen = NetForgetComplete;
    assert(net_view_input(&net, InputKeyOk) == 0 && net.screen == NetEdit);
}

static void test_range_cancel_and_timeout(void) {
    NetView net = {.screen = NetStatus};
    const uint8_t local[] = {192, 168, 4, 65};
    memcpy(net.status + WBLP_NET_IP_OFFSET, local, sizeof(local));
    net_view_open_range(&net);
    assert(net.range_block == 2 && net.range_visible);
    assert(net_view_input(&net, InputKeyOk) == WBLP_RANGE_START);
    uint8_t payload[WBLP_RANGE_SIZE] = {WBLP_RANGE_RUNNING, 4, 192, 168, 4, 64, 0x0c};
    const WblpFrame frame = {.type = WBLP_RANGE_RESULT, .size = sizeof(payload), .payload = payload};
    payload[WBLP_RANGE_FIRST + 3] = 32;
    assert(!net_view_range_reply(&net, WBLP_RANGE_STATUS, &frame));
    payload[WBLP_RANGE_FIRST + 3] = 64;
    assert(net_view_range_reply(&net, WBLP_RANGE_STATUS, &frame));
    assert(net_view_input(&net, InputKeyDown) == 0 && net.range_cursor == 1);
    assert(net_view_input(&net, InputKeyRight) == 0 && net.range_block == 2);

    assert(net_view_input(&net, InputKeyOk) == WBLP_RANGE_STOP && net.range_stopping);
    payload[WBLP_RANGE_PROGRESS] = 5;
    assert(net_view_range_reply(&net, WBLP_RANGE_STATUS, &frame));
    assert(net.range_result[WBLP_RANGE_PROGRESS] == 4);
    assert(net_view_input(&net, InputKeyOk) == 0 && net.range_stopping);
    assert(net_view_input(&net, InputKeyBack) == 0 && !net.range_visible);
    net_view_open_range(&net);
    assert(net.range_visible && net.range_stopping);
    assert(!net_view_range_reply(&net, WBLP_RANGE_STOP, &frame));
    memset(payload, 0, sizeof(payload));
    payload[WBLP_RANGE_PROGRESS] = 1;
    assert(!net_view_range_reply(&net, WBLP_RANGE_STOP, &frame));
    payload[WBLP_RANGE_PROGRESS] = 0;
    assert(net_view_range_reply(&net, WBLP_RANGE_STOP, &frame));
    assert(!net.range_stopping && !net.range_cursor && net.range_result[WBLP_RANGE_STATE] == WBLP_RANGE_IDLE);

    assert(net_view_input(&net, InputKeyOk) == WBLP_RANGE_START);
    assert(net_view_range_timeout(&net, WBLP_RANGE_START) == WBLP_RANGE_STOP);
    assert(net.range_timed_out && net.range_stopping);
    assert(net_view_range_reply(&net, WBLP_RANGE_STOP, &frame));
    assert(net.range_timed_out && !net.range_stopping && net.range_result[WBLP_RANGE_STATE] == WBLP_RANGE_FAILED);
    assert(net_view_input(&net, InputKeyOk) == WBLP_RANGE_START && !net.range_timed_out);
    assert(net_view_input(&net, InputKeyBack) == WBLP_RANGE_STOP && !net.range_visible);
    assert(net_view_range_timeout(&net, WBLP_RANGE_STOP) == 0 && !net.range_stopping);
}

static void test_join_mixed_wifi_as_wpa2(void) {
    uint8_t record[WBLP_WIFI_RECORD_SIZE] = {[WBLP_WIFI_AUTH] = WBLP_WIFI_AUTH_WPA_MIXED};
    NetView net = {0};
    net_view_open(&net, record);
    assert(net.auth == WBLP_WIFI_AUTH_WPA2);
    assert(net.screen == NetEdit && net.wifi_load);
    assert(!wblp_net_auth_supported(net_view_join_auth(WBLP_WIFI_AUTH_WPA)));
    assert(net_view_join_auth(WBLP_WIFI_AUTH_WPA3) == WBLP_WIFI_AUTH_WPA3);
}

static void test_network_tools(void) {
    NetView net = {
        .screen = NetStatus,
        .status = {WBLP_NET_CONNECTED},
        .diagnostics_supported = true,
        .tcp_supported = true,
    };
    assert(net_view_input(&net, InputKeyOk) == 0 && net.tools_visible);
    assert(net_view_input(&net, InputKeyOk) == WBLP_NET_PING_GATEWAY && !net.tools_visible);
    net.result[1] = WBLP_DIAG_OK;
    assert(net_view_input(&net, InputKeyBack) == 0 && net.diagnostics == DiagClosed);
    assert(net_view_input(&net, InputKeyOk) == 0 && net.tools_visible);
    assert(net_view_input(&net, InputKeyDown) == 0);
    assert(net_view_input(&net, InputKeyOk) == 0 && net.range_visible && !net.tools_visible);
    assert(net_view_input(&net, InputKeyBack) == 0 && !net.range_visible);
    assert(net_view_input(&net, InputKeyOk) == 0 && net.tools_visible);
    assert(net_view_input(&net, InputKeyBack) == 0 && !net.tools_visible && net.screen == NetStatus);
}

int main(void) {
    test_network_tools();
    test_join_mixed_wifi_as_wpa2();
    test_range_cancel_and_timeout();
    test_saved_wifi_choice();
    test_forget_wifi_choice();
    test_manual_get();
    NetView net = {0};
    net.screen = NetStatus;
    net.status[0] = WBLP_NET_CONNECTED;
    net.tcp_supported = net.http_supported = net.https_supported = true;
    assert(net_view_input(&net, InputKeyUp) == 0 && net.profiles.pending == ProfileLoad);
    const ServerProfile server = {
        .endpoint = {192, 0, 2, 1, 187, 1},
        .host_length = 11, .host = "lab.example",
        .kind = WBLP_DIAG_HTTPS, .status = WBLP_DIAG_OK, .http_status = 200
    };
    uint8_t index, name[WBLP_DIAG_NAME_MAX];
    assert(profile_put(&net.profiles.store, &server, &index));
    net.profiles.pending = ProfileNoOp;
    assert(net_view_input(&net, InputKeyOk) == WBLP_NET_DNS_LOOKUP);
    assert(!net.profiles.visible && net_view_dns_request(&net, name) == 11);
    assert(!memcmp(name, "lab.example", 11));

    const uint8_t resolved[] = {192, 0, 2, 9};
    memcpy(net.resolved, resolved, sizeof(net.resolved));
    net.result[1] = WBLP_DIAG_OK;
    assert(net_view_profile_result(&net) == WBLP_NET_TCP_CHECK);
    assert(net.endpoint[3] == 9 && wblp_u16(net.endpoint + 4) == 443);
    net.result[1] = WBLP_DIAG_OK;
    assert(net_view_profile_result(&net) == WBLP_NET_HTTPS_HEAD);
    net.result[1] = WBLP_DIAG_OK;
    net.result[4] = 42;
    net.result[10] = 204;
    assert(net_view_profile_result(&net) == 0 && net.profiles.pending == ProfileUpdate);
    assert(net.profiles.selected.endpoint[3] == 9);
    assert(net.profiles.selected.http_status == 204 && net.profiles.selected.elapsed_ms == 42);
    assert(net_view_input(&net, InputKeyBack) == 0 && net.profiles.visible);
    net.profiles.pending = ProfileNoOp;

    assert(net_view_input(&net, InputKeyOk) == WBLP_NET_DNS_LOOKUP);
    assert(net_view_input(&net, InputKeyBack) == WBLP_NET_DIAG_CANCEL);
    assert(net.profiles.visible && net.profiles.run == ProfileRunIdle);
    assert(net_view_input(&net, InputKeyRight) == 0 && net.profiles.confirm_delete);
    assert(net_view_input(&net, InputKeyBack) == 0 && !net.profiles.confirm_delete);
    assert(net.profiles.pending == ProfileNoOp && net.profiles.store.count == 1);
}
