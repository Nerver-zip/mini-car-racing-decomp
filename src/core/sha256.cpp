#include "mcr/core/sha256.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

namespace mcr {
namespace {

constexpr std::array<std::uint32_t, 64> round_constants{
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U,
    0xab1c5ed5U, 0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU,
    0x9bdc06a7U, 0xc19bf174U, 0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU,
    0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU, 0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
    0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU,
    0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U, 0xa2bfe8a1U, 0xa81a664bU,
    0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U, 0x19a4c116U,
    0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U,
    0xc67178f2U};

} // namespace

void Sha256::block(const std::byte *data) noexcept {
    std::array<std::uint32_t, 64> w;
    for (std::size_t i = 0; i < 16U; ++i) {
        const auto at = [&](std::size_t k) {
            return std::to_integer<std::uint32_t>(data[i * 4U + k]);
        };
        w[i] = at(0) << 24U | at(1) << 16U | at(2) << 8U | at(3);
    }
    for (std::size_t i = 16U; i < w.size(); ++i) {
        const auto s0 = std::rotr(w[i - 15U], 7) ^ std::rotr(w[i - 15U], 18) ^ (w[i - 15U] >> 3U);
        const auto s1 = std::rotr(w[i - 2U], 17) ^ std::rotr(w[i - 2U], 19) ^ (w[i - 2U] >> 10U);
        w[i] = w[i - 16U] + s0 + w[i - 7U] + s1;
    }
    auto [a, b, c, d, e, f, g, h] = state_;
    for (std::size_t i = 0; i < w.size(); ++i) {
        const auto sum1 = std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25);
        const auto first = h + sum1 + ((e & f) ^ (~e & g)) + round_constants[i] + w[i];
        const auto sum0 = std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22);
        const auto second = sum0 + ((a & b) ^ (a & c) ^ (b & c));
        h = g;
        g = f;
        f = e;
        e = d + first;
        d = c;
        c = b;
        b = a;
        a = first + second;
    }
    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
    state_[5] += f;
    state_[6] += g;
    state_[7] += h;
}

void Sha256::update(std::span<const std::byte> bytes) noexcept {
    if (bytes.empty())
        return;
    total_ += bytes.size();
    if (pending_size_) {
        const auto take = std::min(bytes.size(), pending_.size() - pending_size_);
        std::memcpy(pending_.data() + pending_size_, bytes.data(), take);
        pending_size_ += take;
        bytes = bytes.subspan(take);
        if (pending_size_ < pending_.size())
            return;
        block(pending_.data());
        pending_size_ = 0;
    }
    while (bytes.size() >= pending_.size()) {
        block(bytes.data());
        bytes = bytes.subspan(pending_.size());
    }
    if (!bytes.empty())
        std::memcpy(pending_.data(), bytes.data(), bytes.size());
    pending_size_ = bytes.size();
}

Sha256::Digest Sha256::finish() noexcept {
    const auto bits = total_ * 8U;
    std::array<std::byte, 72> tail{};
    tail[0] = std::byte{0x80};
    const auto zeros = (pending_size_ < 56U ? 56U : 120U) - pending_size_;
    for (std::size_t i = 0; i < 8U; ++i)
        tail[zeros + i] = static_cast<std::byte>(bits >> (56U - 8U * i));
    update(std::span(tail).first(zeros + 8U));
    Digest digest;
    for (std::size_t i = 0; i < digest.size(); ++i)
        digest[i] = static_cast<std::byte>(state_[i / 4U] >> (24U - 8U * (i % 4U)));
    return digest;
}

Sha256::Digest sha256(std::span<const std::byte> bytes) noexcept {
    Sha256 hash;
    hash.update(bytes);
    return hash.finish();
}

std::string to_hex(std::span<const std::byte> bytes) {
    constexpr char digits[] = "0123456789abcdef";
    std::string text;
    text.reserve(bytes.size() * 2U);
    for (const auto byte : bytes) {
        text.push_back(digits[std::to_integer<unsigned>(byte) >> 4U]);
        text.push_back(digits[std::to_integer<unsigned>(byte) & 15U]);
    }
    return text;
}

std::string sha256_hex(std::span<const std::byte> bytes) { return to_hex(sha256(bytes)); }

} // namespace mcr
