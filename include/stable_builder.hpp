// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "typestate_builder.hpp"
#include <exception>
#include <optional>

namespace typestate_builder::detail {

// 独立的可选策略。一次分配容纳所有候选槽，只有已选字段含有活对象。
// 只转交所有权，未选的重型字段不需要默认构造。
template<typename T>
struct Holder { std::optional<T> field; };

template<typename... Fields>
class StableData {
    struct Pool : Holder<Fields>... {};
    // 所有权仅在本类内部传递。支持 C++20 常量求值，不暴露分配地址。
    Pool* pool_ = nullptr;

    template<typename T>
    constexpr std::optional<T>& slot() {
        // 如果对已转移所有权的旧状态再次操作，立即终止，避免解引用空指针。
        if (!pool_) std::terminate();
        return static_cast<Holder<T>&>(*pool_).field;
    }

public:
    constexpr StableData() : pool_(new Pool{}) {}
    constexpr ~StableData() { delete pool_; }

    StableData(const StableData&) = delete;
    StableData& operator=(const StableData&) = delete;
    constexpr StableData(StableData&& other) noexcept
        : pool_(std::exchange(other.pool_, nullptr)) {}
    constexpr StableData& operator=(StableData&& other) noexcept {
        if (this != &other) {
            delete pool_;
            pool_ = std::exchange(other.pool_, nullptr);
        }
        return *this;
    }

    template<typename T, typename Value>
    constexpr StableData(std::in_place_type_t<T>, StableData& old, Value&& v) {
        // 新字段构造成功后才转交存储。若构造抛出异常，旧状态仍拥有原来的字段。
        old.template slot<T>().emplace(std::forward<Value>(v));
        pool_ = std::exchange(old.pool_, nullptr);
    }

    template<typename T>
    constexpr T&& take() { return std::move(*slot<T>()); }
};

struct Stable {
    template<typename All, typename>
    using Data = typename All::template As<StableData>;
};

} // namespace typestate_builder::detail

namespace typestate_builder {
template<auto Factory>
using StableBuilderImpl = decltype(detail::initial<Factory, detail::Stable>(
    std::declval<typename decltype(detail::signature<Factory>())::type>()));
} // namespace typestate_builder
