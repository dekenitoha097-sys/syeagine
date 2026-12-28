#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace syeagine::assets {

struct AssetId {
    std::uint64_t value{};

    [[nodiscard]] static AssetId fromUri(std::string_view uri) noexcept {
        constexpr std::uint64_t offsetBasis = 14695981039346656037ULL;
        constexpr std::uint64_t prime = 1099511628211ULL;
        std::uint64_t hash = offsetBasis;
        for (const unsigned char byte : uri) {
            hash ^= byte;
            hash *= prime;
        }
        return {hash == 0 ? 1 : hash};
    }

    [[nodiscard]] static AssetId fromPath(const std::filesystem::path &path) {
        return fromUri(path.lexically_normal().generic_string());
    }

    [[nodiscard]] explicit operator bool() const noexcept {
        return value != 0;
    }

    friend bool operator==(AssetId, AssetId) = default;
};

struct AssetIdHash {
    [[nodiscard]] std::size_t operator()(AssetId id) const noexcept {
        return static_cast<std::size_t>(id.value);
    }
};

} // namespace syeagine::assets
