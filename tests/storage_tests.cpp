// SPDX-License-Identifier: Apache-2.0
// C++20。验证生命周期、异常路径、左值、中间状态分支和两种存储策略。
#include "stable_builder.hpp"
#include <concepts>
#include <memory>
#include <utility>

namespace tests {
using namespace typestate_builder;
TYPESTATE_BUILDER_FIELD(A, a, int);
TYPESTATE_BUILDER_FIELD(B, b, int);
TYPESTATE_BUILDER_FIELD(Pair, pair, std::pair<int, int>);
TYPESTATE_BUILDER_FIELD(Handle, handle, std::unique_ptr<int>);

constexpr int sum(A a, B b, Pair p) noexcept {
    return a.value + b.value + p.value.first + p.value.second;
}
static_assert(BuilderImpl<sum>{}.b(1).a(2).pair({3, 4}).build() == 10);
static_assert(StableBuilderImpl<sum>{}.pair({3, 4}).b(1).a(2).build() == 10);
static_assert(std::copy_constructible<BuilderImpl<sum>>);
static_assert(!std::copy_constructible<StableBuilderImpl<sum>>);

constexpr bool branch() {
    auto first = BuilderImpl<sum>{}.a(1);
    auto second = first;
    return std::move(first).b(2).pair({3, 4}).build() == 10
        && std::move(second).pair({3, 5}).b(2).build() == 11;
}
static_assert(branch());

// 兼容手写的 CRTP Setter。
struct Offset {
    int value;
    template<typename S>
    struct Mixin : detail::SetterBase<S, Offset> {
        constexpr auto offset(int n) && { return this->set(Offset{n + 1}); }
    };
};
constexpr auto read = [](Offset n) { return n.value; };
static_assert(BuilderImpl<read>{}.offset(1).build() == 2);
static_assert(StableBuilderImpl<read>{}.offset(1).build() == 2);

constexpr auto resource = []<
    typename T = OneOf<AllOf<A, Handle>, B>,
    typename P = WhenSet<Handle, Optional<Pair>>>(T t, P p) -> int {
    if constexpr (std::is_same_v<T, B>) return t.value;
    else {
        int v = t.template get<A>() + *t.template get<Handle>();
        if constexpr (std::same_as<P, Pair>) v += p.value.first;
        return v;
    }
};
template<typename S> concept Ready = requires(S s) { std::move(s).build(); };
template<typename S> concept HasB = requires(S s) { std::move(s).b(2); };

template<template<auto> typename Builder>
bool testResource() {
    using R = Builder<resource>;
    auto half = R{}.handle(std::make_unique<int>(4));
    static_assert(!Ready<decltype(half)> && !HasB<decltype(half)>);
    static_assert(!std::copy_constructible<decltype(half)>);
    auto full = std::move(half).pair({5, 6}).a(3);
    return std::move(full).build() == 12 && R{}.b(7).build() == 7;
}

struct Fault {};
struct Tracked {
    static inline int alive = 0;
    static inline bool fail = false;
    int id;
    explicit Tracked(int n) : id(n) { ++alive; }
    Tracked(const Tracked& x) : id(x.id) {
        if (fail) throw Fault{};
        ++alive;
    }
    Tracked(Tracked&& x) noexcept : id(std::exchange(x.id, -1)) { ++alive; }
    ~Tracked() { --alive; }
};
TYPESTATE_BUILDER_FIELD(X, x, Tracked);
TYPESTATE_BUILDER_FIELD(Y, y, Tracked);
int testFactory(X x, Y y) { return x.value.id + y.value.id; }

bool lifetime() {
    using S = StableBuilderImpl<testFactory>;
    auto s = S{}.x(Tracked{10});
    auto t = S{}.x(Tracked{20});
    t = std::move(s); // 目标原来的池要被释放
    if (Tracked::alive != 1) return false;
    auto u = std::move(t);
    const Tracked y{13};
    Tracked::fail = true;
    try {
        auto unused = std::move(u).y(y);
        (void)unused;
        return false;
    } catch (const Fault&) {
        if (Tracked::alive != 2) return false;
    }
    Tracked::fail = false;
    return std::move(u).y(y).build() == 23;
}
} // namespace tests

int main() {
    using namespace tests;
    if (!testResource<BuilderImpl>() || !testResource<StableBuilderImpl>()) return 1;
    if (!lifetime() || Tracked::alive != 0) return 2;
    return 0;
}
