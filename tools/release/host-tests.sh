#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."

suite_dir=$(mktemp -d)
trap 'rm -rf "$suite_dir"' EXIT
shared=(-Iprotocol/shared)
firmware=(-Ifirmware/include "${shared[@]}")
profile_flags=(-Itests/profile_sdk -Iflipper/profiles -Iflipper/saved "${shared[@]}")
wifi_flags=(-Itests/wifi_sdk "${firmware[@]}")
saved_sources=(flipper/saved/slots.c flipper/saved/saved_data.c flipper/saved/saved_storage.c)
profile_sources=(flipper/profiles/profile_store.c flipper/profiles/profile_storage.c)

run_c() {
    local name=$1
    shift
    echo "C: $name"
    "${CC:-cc}" -std=c11 -Wall -Wextra "$@" "tests/${name}_test.c" -o "$suite_dir/$name"
    "$suite_dir/$name"
}

run_cpp() {
    local name=$1
    shift
    echo "C++: $name"
    "${CXX:-c++}" -std=c++17 -Wall -Wextra "$@" "tests/${name}_test.cpp" -o "$suite_dir/$name"
    "$suite_dir/$name"
}

run_c wblp "${shared[@]}"
run_c signal_history -Iflipper/signal
run_c link_tabs -Itests/profile_sdk
run_c profile_store "${profile_flags[@]}" "${saved_sources[@]}" "${profile_sources[@]}" \
    flipper/network/wifi_storage.c
run_c profile_workflow "${profile_flags[@]}" flipper/profiles/profile_store.c \
    flipper/profiles/profile_view.c flipper/network/net_view.c flipper/network/mdns_view.c
run_cpp wifi_scan "${wifi_flags[@]}" firmware/src/wifi_scan.cpp
run_cpp network_station "${wifi_flags[@]}" firmware/src/network_station.cpp
run_cpp dns_message "${firmware[@]}" firmware/src/dns_message.cpp
run_cpp mdns_message "${firmware[@]}" firmware/src/mdns_message.cpp
run_cpp mdns_discovery -Itests/mdns_sdk -Itests/link_sdk "${firmware[@]}" \
    firmware/src/mdns_discovery.cpp firmware/src/mdns_message.cpp
run_cpp radio_dispatch -Itests/link_sdk "${firmware[@]}" firmware/src/main.cpp firmware/src/module_diagnostics.cpp
run_cpp tls_transport -Dsettimeofday=link_test_settimeofday -Itests/tls_sdk \
    "${firmware[@]}" firmware/src/tls_transport.cpp

"${PYTHON:-python3}" -m unittest discover -s tests -p link_tools_test.py

if [[ ${WILDBOAR_LOOPBACK_TESTS:-0} == 1 ]]; then
    run_cpp tcp_check -Itests/tcp_host "${firmware[@]}" -pthread firmware/src/tcp_check.cpp
    run_cpp http_head -DTEST_HTTP_LOOPBACK -Itests/tcp_host "${firmware[@]}" -pthread firmware/src/http_head.cpp firmware/src/tcp_check.cpp
fi
