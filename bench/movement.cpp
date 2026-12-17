// SPDX-License-Identifier: Apache-2.0
// g++ -std=c++20 -O2 -I../include movement.cpp
#include "typestate_builder.hpp"
#ifdef TEST_STABLE
#include "stable_builder.hpp"
#endif
#include <cstdio>

// 拷贝与移动都有可观察的副作用，O2 不能任意删掉它们。
struct Counter {
    static inline int copies = 0;
    static inline int moves = 0;
    int id;
    explicit Counter(int value) : id(value) {}
    Counter(const Counter& other) : id(other.id) { ++copies; }
    Counter(Counter&& other) noexcept : id(other.id) { ++moves; other.id = -1; }
};
using namespace typestate_builder;
TYPESTATE_BUILDER_FIELD(A, a, Counter);
TYPESTATE_BUILDER_FIELD(B, b, Counter);
TYPESTATE_BUILDER_FIELD(C, c, Counter);
TYPESTATE_BUILDER_FIELD(D, d, Counter);
TYPESTATE_BUILDER_FIELD(E, e, Counter);
TYPESTATE_BUILDER_FIELD(F, f, Counter);
TYPESTATE_BUILDER_FIELD(G, g, Counter);
TYPESTATE_BUILDER_FIELD(H, h, Counter);

int flat(A a, B b, C c, D d, E e, F f, G g, H h) {
    return a.value.id + 2*b.value.id + 3*c.value.id + 4*d.value.id
         + 5*e.value.id + 6*f.value.id + 7*g.value.id + 8*h.value.id;
}
inline constexpr auto grouped = []<typename T = AllOf<A, B, C, D, E, F, G, H>>(T fields) -> int {
    return fields.template get<A>().id + 2*fields.template get<B>().id
         + 3*fields.template get<C>().id + 4*fields.template get<D>().id
         + 5*fields.template get<E>().id + 6*fields.template get<F>().id
         + 7*fields.template get<G>().id + 8*fields.template get<H>().id;
};
#ifdef TEST_STABLE
template<auto Fn> using Builder = StableBuilderImpl<Fn>;
#else
template<auto Fn> using Builder = BuilderImpl<Fn>;
#endif

template<auto Fn, bool Lvalue>
bool measure(const char* label) {
    Counter::moves = Counter::copies = 0;
    Counter input{1};
    auto state = [&] {
        auto first = Builder<Fn>{}.h(Counter{8}).b(Counter{2}).f(Counter{6})
            .e(Counter{5}).c(Counter{3}).g(Counter{7}).d(Counter{4});
        if constexpr (Lvalue) return std::move(first).a(input);
        else return std::move(first).a(Counter{1});
    }();
    const int staging = Counter::moves;
    const int result = std::move(state).build();
    std::printf("%s  copies=%d  setters=%d  build=%d  moves=%d  result=%d\n",
        label, Counter::copies, staging, Counter::moves - staging, Counter::moves, result);
    return result == 204 && Counter::copies == int(Lvalue);
}
int main() {
    return measure<flat,false>("flat   ") && measure<grouped,false>("grouped")
        && measure<flat,true>("lvalue ") ? 0 : 1;
}
