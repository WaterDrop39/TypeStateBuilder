// SPDX-License-Identifier: Apache-2.0
#include "cuboid.hpp"
#include <iostream>

namespace example {
static_assert(Measurements{}.width(3).build().size == 1);
static_assert(Measurements{}.volume(24).height(4).build().get<Height>() == 4);
static_assert(Measurements{}.width(3).height(4).length(2).build().size == 3);
static_assert(!Cuboid::Builder{}.width(0).height(4).volume(24).build());
} // namespace example

int main() {
    using example::Cuboid;
    const auto box = Cuboid::Builder{}.volume(24).width(3).length(2).build();
    if (!box) return 1;
    std::cout << box->length << " x " << box->width << " x " << box->height
              << " = " << box->volume << '\n';
}
