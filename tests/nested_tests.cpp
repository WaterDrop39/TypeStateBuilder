// SPDX-License-Identifier: Apache-2.0
// 嵌套参数组与旧规则的组合测试。所有路径检查都在编译期进行。
#include "typestate_builder.hpp"
#include <bit>
#include <concepts>
#include <memory>

namespace tests {
using namespace typestate_builder;
TYPESTATE_BUILDER_FIELD(A, a, int);
TYPESTATE_BUILDER_FIELD(B, b, int);
TYPESTATE_BUILDER_FIELD(C, c, int);
TYPESTATE_BUILDER_FIELD(D, d, int);
TYPESTATE_BUILDER_FIELD(E, e, int);

template<typename T> concept HasA = requires(T x) { std::move(x).a(1); };
template<typename T> concept HasB = requires(T x) { std::move(x).b(2); };
template<typename T> concept HasC = requires(T x) { std::move(x).c(3); };
template<typename T> concept HasD = requires(T x) { std::move(x).d(4); };
template<typename T> concept HasE = requires(T x) { std::move(x).e(5); };
template<typename T> concept Ready = requires(T x) { std::move(x).build(); };

template<typename R>
inline constexpr auto collect = []<typename S = R>(S values) -> S { return values; };
template<typename R> using Builder = BuilderImpl<collect<R>>;

// 任取两条分支。全部合法的终态只有 ABC、ABDE、CDE。
// 枚举调用顺序，同时独立验证每一步是否可扩展到上述三种终态。
using Two = Builder<Choose<2, 2, AllOf<A, B>, C, AllOf<D, E>>>;
constexpr bool extendable(unsigned mask) {
    return (mask & ~7u) == 0 || (mask & ~27u) == 0 || (mask & ~28u) == 0;
}
template<unsigned Mask = 0, typename T>
constexpr int walk(T state) {
    constexpr bool done = Mask == 7 || Mask == 27 || Mask == 28;
    static_assert(Ready<T> == done);
    static_assert(HasA<T> == (!(Mask & 1) && extendable(Mask | 1)));
    static_assert(HasB<T> == (!(Mask & 2) && extendable(Mask | 2)));
    static_assert(HasC<T> == (!(Mask & 4) && extendable(Mask | 4)));
    static_assert(HasD<T> == (!(Mask & 8) && extendable(Mask | 8)));
    static_assert(HasE<T> == (!(Mask & 16) && extendable(Mask | 16)));
    if constexpr (done) {
        const auto s = T(state).build();
        using S = std::remove_cv_t<decltype(s)>;
        static_assert(S::size == static_cast<std::size_t>(std::popcount(Mask)));
        if constexpr (Mask == 7) static_assert(std::same_as<S, Selection<A, B, C>>);
        if constexpr (Mask == 27) static_assert(std::same_as<S, Selection<A, B, D, E>>);
        if constexpr (Mask == 28) static_assert(std::same_as<S, Selection<C, D, E>>);
        if constexpr (Mask & 1) if (s.template get<A>() != 1) return -1000;
        if constexpr (Mask & 2) if (s.template get<B>() != 2) return -1000;
        if constexpr (Mask & 4) if (s.template get<C>() != 3) return -1000;
        if constexpr (Mask & 8) if (s.template get<D>() != 4) return -1000;
        if constexpr (Mask & 16) if (s.template get<E>() != 5) return -1000;
        return 1;
    }
    int n = 0;
    if constexpr (HasA<T>) n += walk<Mask | 1>(T(state).a(1));
    if constexpr (HasB<T>) n += walk<Mask | 2>(T(state).b(2));
    if constexpr (HasC<T>) n += walk<Mask | 4>(T(state).c(3));
    if constexpr (HasD<T>) n += walk<Mask | 8>(T(state).d(4));
    if constexpr (HasE<T>) n += walk<Mask | 16>(T(state).e(5));
    return n;
}
static_assert(walk(Two{}) == 36);
static_assert(std::same_as<decltype(Two{}.a(1).d(4).b(2).e(5)),
                           decltype(Two{}.e(5).b(2).d(4).a(1))>);

// 达到下界后可构造，一旦开启另一条复合分支，必须把它补齐。
using Range = Builder<Choose<1, 2, AllOf<A, B>, C, AllOf<D, E>>>;
static_assert(Ready<decltype(Range{}.c(3))>);
static_assert(!Ready<decltype(Range{}.c(3).a(1))>);
static_assert(!HasE<decltype(Range{}.c(3).a(1))>);
static_assert(Ready<decltype(Range{}.c(3).a(1).b(2))>);

// 可省略整组，填写一半时仍然不能 build。分支内部也可以有可选字段。
using Maybe = Builder<Optional<OneOf<AllOf<A, B>, C>>>;
static_assert(std::same_as<decltype(Maybe{}.build()), Omitted>);
static_assert(!Ready<decltype(Maybe{}.a(1))>);
static_assert(Maybe{}.b(2).a(1).build().get<A>() == 1);
using Local = Builder<OneOf<AllOf<A, Optional<B>>, C>>;
static_assert(!Ready<decltype(Local{}.b(2))> && !HasC<decltype(Local{}.b(2))>);
static_assert(HasB<decltype(Local{}.a(1))> && Ready<decltype(Local{}.a(1))>);
static_assert(std::same_as<decltype(Local{}.a(1).build()), Selection<A>>);

// 更深层的互斥和区间。同一条已选分支内可以继续增加字段。
using Deep = Builder<OneOf<AllOf<A, OneOf<B, AllOf<C, D>>>, E>>;
using Half = decltype(Deep{}.d(4));
static_assert(HasA<Half> && HasC<Half> && !HasB<Half> && !HasE<Half> && !Ready<Half>);
static_assert(std::same_as<decltype(Deep{}.d(4).a(1).c(3).build()), Selection<A,C,D>>);
static_assert(Deep{}.b(2).a(1).build().get<B>() == 2);
static_assert(Deep{}.e(5).build().value == 5);
using NestedRange = Builder<OneOf<Choose<1, 2, A, B>, C>>;
using One = decltype(NestedRange{}.b(2));
static_assert(HasA<One> && !HasC<One> && Ready<One>);
static_assert(std::same_as<decltype(NestedRange{}.b(2).build()), Selection<B>>);

// 条件目标是复合分支，触发字段可以位于其他嵌套组内。
constexpr auto gated = []<
    typename X = OneOf<AllOf<A, B>, C>,
    typename Y = WhenAnySet<A, B, Optional<D>>,
    typename Z = WhenAllSet<A, B, E>>
    (X, Y, Z) -> bool { return true; };
using Gate = BuilderImpl<gated>;
static_assert(!HasD<Gate> && !HasE<Gate>);
static_assert(HasD<decltype(Gate{}.b(2))> && !HasE<decltype(Gate{}.b(2))>);
static_assert(!Ready<decltype(Gate{}.b(2).a(1))>);
static_assert(Gate{}.b(2).d(4).a(1).e(5).build());
static_assert(Gate{}.c(3).build());
using BranchIf = Builder<AllOf<A, WhenSet<A, OneOf<AllOf<B,C>, D>>>>;
static_assert(!HasB<BranchIf> && !HasD<BranchIf>);
static_assert(!Ready<decltype(BranchIf{}.a(1))>);
static_assert(!HasD<decltype(BranchIf{}.a(1).c(3))>);
static_assert(BranchIf{}.a(1).c(3).b(2).build().get<B>() == 2);

// 同一分支可以拥有只能移动的资源。
TYPESTATE_BUILDER_FIELD(Resource, resource, std::unique_ptr<int>);
using ResourceBuilder = Builder<OneOf<AllOf<Resource, A>, B>>;
} // namespace tests

int main() {
    using namespace tests;
    auto selected = ResourceBuilder{}.resource(std::make_unique<int>(42)).a(1).build();
    auto owned = std::move(selected).get<Resource>();
    return owned && *owned == 42 ? 0 : 1;
}
