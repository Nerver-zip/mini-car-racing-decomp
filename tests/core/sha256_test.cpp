#include "mcr/core/sha256.hpp"

#include <iostream>
#include <string>
#include <string_view>

namespace {
std::span<const std::byte> bytes(std::string_view text) {
    return std::as_bytes(std::span(text.data(), text.size()));
}
int failures = 0;
void expect(const std::string &actual, std::string_view wanted, const char *what) {
    if (actual == wanted)
        return;
    std::cerr << "FAIL " << what << ": " << actual << '\n';
    ++failures;
}
} // namespace

int main() {
    // FIPS 180-4 and NIST CAVP examples.
    expect(mcr::sha256_hex({}), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
           "empty");
    expect(mcr::sha256_hex(bytes("abc")),
           "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "abc");
    expect(mcr::sha256_hex(bytes("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")),
           "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "two blocks");
    const std::string million(1'000'000, 'a');
    expect(mcr::sha256_hex(bytes(million)),
           "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "million");
    // Every split of a message around the padding boundary agrees.
    for (const std::size_t size : {55U, 56U, 63U, 64U, 65U, 119U, 120U, 128U}) {
        const auto message = million.substr(0, size);
        for (std::size_t cut = 0; cut <= size; ++cut) {
            mcr::Sha256 hash;
            hash.update(bytes(message).first(cut));
            hash.update(bytes(message).subspan(cut));
            expect(mcr::to_hex(hash.finish()), mcr::sha256_hex(bytes(message)), "split");
        }
    }
    return failures ? 1 : 0;
}
