// Host test for curlRequireVerifiedTls (include/util/curl_wrappers.hpp).
// run.sh starts two local TLS servers and passes their ports and CA files:
//   good port:     leaf for "localhost", signed by the test CA
//   mismatch port: leaf for "wrong.example", signed by the test CA
// A rejected handshake must fail, and the trusted one must succeed so the
// failures are known to come from verification and not from the setup.
#include "util/curl_wrappers.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

size_t discard(char*, size_t size, size_t nmemb, void*) { return size * nmemb; }

CURLcode fetch(int port, const std::string& caFile, bool strict) {
    CurlHandle curl;
    if (!curl) {
        return CURLE_FAILED_INIT;
    }
    const std::string url = "https://localhost:" + std::to_string(port) + "/";
    const std::string resolve = "localhost:" + std::to_string(port) + ":127.0.0.1";
    CurlSlist resolveList;
    resolveList.append(resolve.c_str());
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_RESOLVE, static_cast<curl_slist*>(resolveList));
    curl_easy_setopt(curl, CURLOPT_CAINFO, caFile.c_str());
    curl_easy_setopt(curl, CURLOPT_CAPATH, nullptr);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, discard);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    if (strict) {
        curlRequireVerifiedTls(curl);
    } else {
        // The settings the PSN refresh used before this test existed.
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    }
    return curl_easy_perform(curl);
}

int failures = 0;

void expect(const char* name, CURLcode got, bool wantOk) {
    const bool ok = (got == CURLE_OK);
    const bool pass = (ok == wantOk);
    std::printf("%s %s: %s (%d)\n", pass ? "PASS" : "FAIL", name,
                curl_easy_strerror(got), static_cast<int>(got));
    if (!pass) {
        ++failures;
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 5) {
        std::fprintf(stderr, "usage: %s GOOD_PORT MISMATCH_PORT CA_FILE OTHER_CA_FILE\n", argv[0]);
        return 2;
    }
    const int goodPort = std::atoi(argv[1]);
    const int mismatchPort = std::atoi(argv[2]);
    const std::string ca = argv[3];
    const std::string otherCa = argv[4];

    curl_global_init(CURL_GLOBAL_DEFAULT);
    expect("trusted chain and matching host is accepted", fetch(goodPort, ca, true), true);
    expect("untrusted chain is rejected", fetch(goodPort, otherCa, true), false);
    expect("hostname mismatch is rejected", fetch(mismatchPort, ca, true), false);
    expect("disabled verification would accept the untrusted chain", fetch(goodPort, otherCa, false), true);
    curl_global_cleanup();

    return failures == 0 ? 0 : 1;
}
