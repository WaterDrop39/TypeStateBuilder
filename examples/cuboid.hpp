// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "typestate_builder.hpp"
#include <limits>
#include <optional>

namespace example {
using typestate_builder::BuilderImpl;
using typestate_builder::Choose;

TYPESTATE_BUILDER_FIELD(Length, length, double);
TYPESTATE_BUILDER_FIELD(Width, width, double);
TYPESTATE_BUILDER_FIELD(Height, height, double);
TYPESTATE_BUILDER_FIELD(Volume, volume, double);

class Cuboid {
    constexpr Cuboid(double l, double w, double h, double v)
        : length(l), width(w), height(h), volume(v) {}

    static constexpr bool valid(double x) {
        return x > 0 && x <= std::numeric_limits<double>::max();
    }

    struct Factory {
        // 恰好填写三个量。也可写成 Exactly<3, Length, Width, Height, Volume>。
        template<typename S = Choose<3, 3, Length, Width, Height, Volume>>
        constexpr std::optional<Cuboid> operator()(S values) const {
            static_assert(S::size == 3);
            double l = 0, w = 0, h = 0, v = 0;
            if constexpr (S::template has<Length>) l = values.template get<Length>();
            if constexpr (S::template has<Width>)  w = values.template get<Width>();
            if constexpr (S::template has<Height>) h = values.template get<Height>();
            if constexpr (S::template has<Volume>) v = values.template get<Volume>();

            // 在编译期选定一条公式。实际数值要在除法之前检查。
            if constexpr (!S::template has<Length>) {
                if (!valid(w) || !valid(h) || !valid(v)) return std::nullopt;
                l = v / w / h;
            } else if constexpr (!S::template has<Width>) {
                if (!valid(l) || !valid(h) || !valid(v)) return std::nullopt;
                w = v / l / h;
            } else if constexpr (!S::template has<Height>) {
                if (!valid(l) || !valid(w) || !valid(v)) return std::nullopt;
                h = v / l / w;
            } else {
                if (!valid(l) || !valid(w) || !valid(h)) return std::nullopt;
                v = l * w * h;
            }
            if (!valid(l) || !valid(w) || !valid(h) || !valid(v)) return std::nullopt;
            return Cuboid(l, w, h, v);
        }
    };

public:
    using Builder = BuilderImpl<Factory{}>;
    double length, width, height, volume;
};

// 同样四个字段，改为一至三项。示例只返回已有测量值，不凭空推断未知量。
constexpr auto collect = []<typename S = Choose<1, 3, Length, Width, Height, Volume>>
    (S values) -> S { return values; };
using Measurements = BuilderImpl<collect>;
} // namespace example
