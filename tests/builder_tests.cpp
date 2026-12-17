// SPDX-License-Identifier: Apache-2.0
// C++20。编译期穷举长度为 0 至 3 的所有不重复调用路径，并核对接口和实际值。
#include "cuboid.hpp"
#include <bit>
#include <concepts>
#include <memory>

namespace test {
using namespace typestate_builder;
using namespace example;

template<typename B> concept CanBuild = requires(B b) { std::move(b).build(); };
template<typename B> concept HasLength = requires(B b) { std::move(b).length(2); };
template<typename B> concept HasWidth = requires(B b) { std::move(b).width(3); };
template<typename B> concept HasHeight = requires(B b) { std::move(b).height(4); };
template<typename B> concept HasVolume = requires(B b) { std::move(b).volume(24); };

using Exact = Cuboid::Builder;
static_assert(std::same_as<OneOf<Width, Length>, Choose<1, 1, Width, Length>>);
static_assert(std::same_as<Exactly<3, Width, Length, Volume>,
                           Choose<3, 3, Width, Length, Volume>>);
static_assert(std::same_as<decltype(Exact{}.width(3).length(2)),
                           decltype(Exact{}.length(2).width(3))>);
static_assert(!std::default_initializable<decltype(Exact{}.length(2))>);

template<bool ThreeOnly, unsigned Mask = 0, typename B>
constexpr int explore(B state) {
    constexpr int n = std::popcount(Mask);
    constexpr bool ready = ThreeOnly ? n == 3 : n >= 1;
    static_assert(CanBuild<B> == ready);
    static_assert(HasLength<B> == (n < 3 && !(Mask & 1)));
    static_assert(HasWidth<B>  == (n < 3 && !(Mask & 2)));
    static_assert(HasHeight<B> == (n < 3 && !(Mask & 4)));
    static_assert(HasVolume<B> == (n < 3 && !(Mask & 8)));

    if constexpr (ready) {
        const auto result = B(state).build();
        if constexpr (ThreeOnly) {
            if (!result || result->length != 2 || result->width != 3 ||
                result->height != 4 || result->volume != 24) return -1000;
        } else {
            using S = std::remove_cv_t<decltype(result)>;
            static_assert(S::size == n);
            static_assert(S::template has<Length> == bool(Mask & 1));
            static_assert(S::template has<Width>  == bool(Mask & 2));
            static_assert(S::template has<Height> == bool(Mask & 4));
            static_assert(S::template has<Volume> == bool(Mask & 8));
            if constexpr (Mask & 1) if (result.template get<Length>() != 2) return -1000;
            if constexpr (Mask & 2) if (result.template get<Width>() != 3) return -1000;
            if constexpr (Mask & 4) if (result.template get<Height>() != 4) return -1000;
            if constexpr (Mask & 8) if (result.template get<Volume>() != 24) return -1000;
        }
    }

    int builds = ready ? 1 : 0;
    if constexpr (HasLength<B>) builds += explore<ThreeOnly, Mask | 1>(B(state).length(2));
    if constexpr (HasWidth<B>)  builds += explore<ThreeOnly, Mask | 2>(B(state).width(3));
    if constexpr (HasHeight<B>) builds += explore<ThreeOnly, Mask | 4>(B(state).height(4));
    if constexpr (HasVolume<B>) builds += explore<ThreeOnly, Mask | 8>(B(state).volume(24));
    return builds;
}

static_assert(explore<true>(Exact{}) == 24);
static_assert(explore<false>(Measurements{}) == 40);

// 同一组触发两个规则。第一次选长或宽可写标签，两者都选后必须补全另一组。
TYPESTATE_BUILDER_FIELD(Label, label, int);
template<typename B> concept HasLabel = requires(B b) { std::move(b).label(7); };
constexpr auto combined = []<
    typename X = Choose<1, 2, Length, Width>,
    typename Y = WhenAllSet<Length, Width, Exactly<2, Height, Volume>>,
    typename Z = WhenAnySet<Length, Width, Optional<Label>>>
    (X, Y y, Z z) -> double {
        double v = 0;
        if constexpr (!std::same_as<Y, Omitted>)
            v = y.template get<Height>() + y.template get<Volume>();
        if constexpr (!std::same_as<Z, Omitted>) v += z.value;
        return v;
    };
using Combined = BuilderImpl<combined>;
using L = decltype(Combined{}.length(2));
using LW = decltype(Combined{}.length(2).width(3));
using WL = decltype(Combined{}.width(3).length(2));
static_assert(!HasLabel<Combined> && HasLabel<L> && HasLabel<LW>);
static_assert(!HasHeight<L> && HasHeight<LW> && HasVolume<LW>);
static_assert(CanBuild<L> && !CanBuild<LW> && std::same_as<LW, WL>);
static_assert(!CanBuild<decltype(std::declval<LW>().height(4))>);
static_assert(!HasLabel<decltype(Combined{}.width(3).label(7).length(2))>);
static_assert(Combined{}.length(2).build() == 0);
static_assert(Combined{}.width(3).label(7).length(2).volume(24).height(4).build() == 35);

// 0 下界、0 上界、全选、可跳过的多选组。
template<typename Rule>
constexpr auto countOnly = []<typename S = Rule>(S) -> std::size_t {
    if constexpr (std::same_as<S, Omitted>) return 0;
    else if constexpr (requires { S::size; }) return S::size;
    else return 1;
};
template<typename R> using Group = BuilderImpl<countOnly<R>>;
using NoFields = Group<Choose<0, 0, Length, Width>>;
using UpToOne = Group<Choose<0, 1, Length, Width>>;
using All = Group<Exactly<2, Length, Width>>;
using Maybe = Group<Optional<Exactly<2, Length, Width>>>;
static_assert(!HasWidth<NoFields> && !HasLength<NoFields> && NoFields{}.build() == 0);
static_assert(UpToOne{}.build() == 0 && UpToOne{}.length(1).build() == 1);
static_assert(!HasWidth<decltype(UpToOne{}.length(1))>);
static_assert(!CanBuild<All> && All{}.width(1).length(2).build() == 2);
static_assert(Maybe{}.build() == 0 && !CanBuild<decltype(Maybe{}.width(1))>);
static_assert(Maybe{}.length(2).width(1).build() == 2);

// 无默认构造函数且只能移动的字段也能加入多选组。
struct Owned {
    std::unique_ptr<int> ptr;
    explicit Owned(int n) : ptr(std::make_unique<int>(n)) {}
};
TYPESTATE_BUILDER_FIELD(Payload, payload, Owned);
constexpr auto consume = []<typename S = Choose<1, 2, Length, Payload>>
    (S data) -> int {
        if constexpr (S::template has<Payload>) {
            auto owned = std::move(data).template get<Payload>();
            return *owned.ptr;
        } else return 0;
    };
} // namespace test

int main() {
    using namespace test;
    auto b = BuilderImpl<consume>{}.payload(Owned{42});
    return std::move(b).length(2).build() == 42 ? 0 : 1;
}
