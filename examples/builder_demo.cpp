// SPDX-License-Identifier: Apache-2.0
#include "typestate_builder.hpp"

#include <concepts>
#include <initializer_list>
#include <iostream>
#include <string_view>

using typestate_builder::BuilderImpl;
using typestate_builder::Omitted;
using typestate_builder::OneOf;
using typestate_builder::Optional;
using namespace std::literals;

class Window {
    TYPESTATE_BUILDER_FIELD(Width, width, int);
    TYPESTATE_BUILDER_FIELD(Height, height, int);
    TYPESTATE_BUILDER_FIELD(Windowed, windowed, int);     // 窗口边框宽度
    TYPESTATE_BUILDER_FIELD(Fullscreen, fullscreen, int); // 显示器编号
    TYPESTATE_BUILDER_FIELD(Title, title, std::string_view);

    using Mode = OneOf<Windowed, Fullscreen>;
    using Caption = Optional<Title>;

    constexpr Window(int w, int h, bool full, int option, std::string_view name)
        : width(w), height(h), isFullscreen(full), modeValue(option), title(name) {}

    // 默认模板参数提供规则。真正调用时，M 和 C 由已选择的字段类型推导。
    // 工厂按值接收字段。这里 title 只是视图，示例用字符串字面量保证其寿命。
    struct Factory {
        template<typename M = Mode, typename C = Caption>
        constexpr Window operator()(Width w, Height h, M mode, C caption) const {
            static_assert(Mode::accepts<M>);
            static_assert(Caption::accepts<C> || std::same_as<C, Omitted>);
            auto name = "Untitled"sv;
            if constexpr (std::same_as<C, Title>) name = caption.value;
            return Window(w.value, h.value, std::same_as<M, Fullscreen>, mode.value, name);
        }
    };

    static constexpr Factory create{};

public:
    using Builder = BuilderImpl<create>;

    int width;
    int height;
    bool isFullscreen;
    int modeValue;
    std::string_view title;
};

namespace checks {
template<typename B> concept HasWidth = requires(B b) { std::move(b).width(1); };
template<typename B> concept HasWindowed = requires(B b) { std::move(b).windowed(1); };
template<typename B> concept HasFullscreen = requires(B b) { std::move(b).fullscreen(1); };
template<typename B> concept HasTitle = requires(B b) { std::move(b).title("x"); };
template<typename B> concept CanBuild = requires(B b) { std::move(b).build(); };

using Start = Window::Builder;
using W = decltype(Start{}.width(1920));
using WH = decltype(Start{}.width(1920).height(1080));
using HW = decltype(Start{}.height(1080).width(1920));
using Full = decltype(std::declval<WH>().fullscreen(2));
using Named = decltype(std::declval<Full>().title("Demo"));

static_assert(std::same_as<WH, HW>);
static_assert(HasWidth<Start> && !HasWidth<W>);
static_assert(!CanBuild<Start> && !CanBuild<W> && !CanBuild<WH>);
static_assert(HasWindowed<WH> && HasFullscreen<WH>);
static_assert(!HasWindowed<Full> && !HasFullscreen<Full>);
static_assert(CanBuild<Full> && CanBuild<Named>);
static_assert(HasTitle<Full> && !HasTitle<Named>);
static_assert(!std::default_initializable<Full>);

constexpr auto a = Start{}.height(1080).fullscreen(2).width(1920).build();
constexpr auto b = Start{}.title("Demo").width(800).windowed(5).height(600).build();
static_assert(a.width == 1920 && a.height == 1080 && a.isFullscreen);
static_assert(a.modeValue == 2 && a.title == "Untitled"sv);
static_assert(b.width == 800 && b.height == 600 && !b.isFullscreen);
static_assert(b.modeValue == 5 && b.title == "Demo"sv);
} // namespace checks

int main() {
    for (const auto& w : {checks::a, checks::b}) {
        std::cout << w.title << "  " << w.width << 'x' << w.height
                  << (w.isFullscreen ? "  monitor " : "  border ")
                  << w.modeValue << '\n';
    }
}
