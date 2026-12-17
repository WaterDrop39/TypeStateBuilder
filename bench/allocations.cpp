// SPDX-License-Identifier: Apache-2.0
// 独立测试用翻译单元。只在本测试中替换普通的全局 new/delete，使用 8 个 int 字段。
// g++ -std=c++20 -O0 -I../include allocations.cpp -o allocations
#include "stable_builder.hpp"
#include <cstdlib>
#include <cstdio>
#include <new>

namespace {
std::size_t requests = 0, bytes = 0, releases = 0;
}

void* operator new(std::size_t n) {
    if (auto p = std::malloc(n ? n : 1)) {
        ++requests;
        bytes += n;
        return p;
    }
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept {
    if (p) ++releases;
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept {
    ::operator delete(p);
}

namespace test {
using namespace typestate_builder;
TYPESTATE_BUILDER_FIELD(A, a, int);
TYPESTATE_BUILDER_FIELD(B, b, int);
TYPESTATE_BUILDER_FIELD(C, c, int);
TYPESTATE_BUILDER_FIELD(D, d, int);
TYPESTATE_BUILDER_FIELD(E, e, int);
TYPESTATE_BUILDER_FIELD(F, f, int);
TYPESTATE_BUILDER_FIELD(G, g, int);
TYPESTATE_BUILDER_FIELD(H, h, int);

int sum(A a, B b, C c, D d, E e, F f, G g, H h) {
    return a.value+b.value+c.value+d.value+e.value+f.value+g.value+h.value;
}

template<typename Builder>
bool run(const char* name, std::size_t expected) {
    requests = bytes = releases = 0;
    const int s = Builder{}.a(1).b(2).c(3).d(4).e(5).f(6).g(7).h(8).build();
    const auto n = requests, b = bytes, r = releases;
    std::printf("%s: allocations=%zu, bytes=%zu, releases=%zu\n", name, n, b, r);
    return s == 36 && n == expected && r == n;
}
} // namespace test

int main() {
    using namespace test;
    return run<BuilderImpl<sum>>("inline", 0) && run<StableBuilderImpl<sum>>("stable", 1) ? 0 : 1;
}
