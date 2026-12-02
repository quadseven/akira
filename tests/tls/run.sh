#!/usr/bin/env bash
# Builds and runs the host TLS verification test against local openssl servers.
# Needs: a C++20 compiler, libcurl development files, openssl, python3.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
work="$(mktemp -d)"
pids=()
cleanup() {
    for pid in "${pids[@]}"; do kill "$pid" 2>/dev/null || true; done
    rm -rf "$work"
}
trap cleanup EXIT

cd "$work"

make_ca() {
    openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=$1" \
        -keyout "$1.key" -out "$1.pem" 2>/dev/null
}
make_leaf() {
    local name="$1" host="$2"
    openssl req -newkey rsa:2048 -nodes -subj "/CN=$host" \
        -keyout "$name.key" -out "$name.csr" 2>/dev/null
    printf 'subjectAltName=DNS:%s\nbasicConstraints=CA:FALSE\n' "$host" > "$name.ext"
    openssl x509 -req -in "$name.csr" -CA test-ca.pem -CAkey test-ca.key \
        -CAcreateserial -days 2 -extfile "$name.ext" -out "$name.pem" 2>/dev/null
}

make_ca test-ca
make_ca other-ca
make_leaf good localhost
make_leaf mismatch wrong.example

free_port() {
    python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])'
}

start_server() {
    local name="$1" port="$2"
    openssl s_server -quiet -www -accept "127.0.0.1:$port" \
        -cert "$name.pem" -key "$name.key" >/dev/null 2>&1 &
    pids+=("$!")
    for _ in $(seq 1 50); do
        if python3 -c 'import socket,sys; socket.create_connection(("127.0.0.1", int(sys.argv[1])), 0.2)' "$port" 2>/dev/null; then
            return 0
        fi
        sleep 0.1
    done
    echo "openssl s_server for $name did not start" >&2
    return 1
}

good_port="$(free_port)"
start_server good "$good_port"
mismatch_port="$(free_port)"
start_server mismatch "$mismatch_port"

cxx="${CXX:-c++}"
"$cxx" -std=c++20 -Wall -Wextra -I"$root/include" "$here/curl_tls_test.cpp" \
    -o curl_tls_test $(pkg-config --cflags --libs libcurl 2>/dev/null || echo -lcurl)

./curl_tls_test "$good_port" "$mismatch_port" "$work/test-ca.pem" "$work/other-ca.pem"
