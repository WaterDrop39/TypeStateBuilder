// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>

namespace typestate_builder {

struct Omitted {};

namespace detail {

template<typename... Ts> struct List;

// 只在 decltype 里拼接类型列表。
template<typename... A, typename... B>
auto operator+(List<A...>, List<B...>) -> List<A..., B...>;

template<typename... Lists>
using Join = std::remove_cvref_t<decltype(
    (std::declval<List<>>() + ... + std::declval<Lists>()))>;

template<typename... Ts>
struct List {
    static constexpr std::size_t size = sizeof...(Ts);
    template<typename T>
    static constexpr bool has = (std::is_same_v<T, Ts> || ...);

    template<typename T>
    static constexpr std::size_t count =
        (std::size_t{0} + ... + std::size_t{std::is_same_v<T, Ts>});
    static constexpr bool unique = ((count<Ts> == 1) && ...);

    // 保留原声明顺序。Keep 为 true 取交集，为 false 取差集。
    template<typename Set, bool Keep = true>
    using Filter = Join<std::conditional_t<Set::template has<Ts> == Keep,
                                           List<Ts>, List<>>...>;

    template<template<typename...> typename Container>
    using As = Container<Ts...>;
};

struct Rule {
    using Triggers = List<>;
    static constexpr bool optional = false;
    template<typename> static constexpr bool active = true;
};

// 展开时仍保留规则树。只有 Fields 用于确定 Tuple 中的字段顺序。
template<typename T>
struct Leaf : Rule {
    using Children = List<>;
    using Fields = List<T>;
    template<typename F> static constexpr bool accepts = std::is_same_v<T, F>;
};

template<typename T>
using Slot = std::conditional_t<std::is_base_of_v<Rule, T>, T, Leaf<T>>;

} // namespace detail

// 多字段分支与多选组共用同一种存储，只包含实际填写的字段。
template<typename... Fields>
class Selection {
    std::tuple<Fields...> values_;

public:
    static constexpr std::size_t size = sizeof...(Fields);
    template<typename T>
    static constexpr bool has = detail::List<Fields...>::template has<T>;

    constexpr explicit Selection(Fields&&... fields) : values_(std::move(fields)...) {}

    template<typename T> requires has<T>
    constexpr decltype(auto) get() & { return (std::get<T>(values_).value); }

    template<typename T> requires has<T>
    constexpr decltype(auto) get() const & { return (std::get<T>(values_).value); }

    template<typename T> requires has<T>
    constexpr decltype(auto) get() && { return (std::get<T>(std::move(values_)).value); }
};

template<std::size_t Min, std::size_t Max, typename... Candidates>
struct Choose : detail::Rule {
    static_assert(sizeof...(Candidates) > 0, "Choose needs at least one field");
    static_assert(Min <= Max, "Choose requires Min <= Max");
    static_assert(Max <= sizeof...(Candidates), "Choose Max exceeds field count");

    using Children = detail::List<detail::Slot<Candidates>...>;
    using Fields = detail::Join<typename detail::Slot<Candidates>::Fields...>;
    using Triggers = detail::Join<typename detail::Slot<Candidates>::Triggers...>;
    static constexpr std::size_t minimum = Min;
    static constexpr std::size_t maximum = Max;
    static constexpr bool all = false;
    template<typename T> static constexpr bool accepts = Fields::template has<T>;
};

template<std::size_t N, typename... Fields>
using Exactly = Choose<N, N, Fields...>;

template<typename... Fields>
using OneOf = Exactly<1, Fields...>;

// AllOf 检查所有子规则是否满足，保留子规则自身的可选性和前置条件。
template<typename... Items>
struct AllOf : Exactly<sizeof...(Items), Items...> {
    static constexpr bool all = true;
};

template<typename T>
struct Optional : detail::Slot<T> {
    // Optional<Choose<2,3,...>> 允许 0、2、3 项，填了 1 项仍未完成。
    static constexpr bool optional = true;
};

namespace detail {
template<bool All, typename Target, typename... Keys>
struct Conditional : Slot<Target> {
    using Triggers = Join<typename Slot<Target>::Triggers, List<Keys...>>;
    template<typename Set>
    static constexpr bool active = Slot<Target>::template active<Set> &&
        (All ? (Set::template has<Keys> && ...) : (Set::template has<Keys> || ...));
};

// 与 WhenSet 的写法一致，最后一项是被启用的规则。
template<bool All, typename... Args>
struct ParseCondition {
    static_assert(sizeof...(Args) >= 2, "Provide trigger fields followed by a rule");
    using Types = std::tuple<Args...>;
    template<std::size_t... I>
    static auto parse(std::index_sequence<I...>) -> Conditional<All,
        std::tuple_element_t<sizeof...(I), Types>, std::tuple_element_t<I, Types>...>;
    using type = decltype(parse(std::make_index_sequence<
        (sizeof...(Args) > 0 ? sizeof...(Args) - 1 : 0)>{}));
};
} // namespace detail

template<typename... Args>
using WhenAllSet = typename detail::ParseCondition<true, Args...>::type;

template<typename... Args>
using WhenAnySet = typename detail::ParseCondition<false, Args...>::type;

template<typename Trigger, typename Target>
using WhenSet = WhenAllSet<Trigger, Target>;

namespace detail {

// started 决定父组名额是否已占用，ready 决定当前分支能否完成构造。
// 例如先设置 Password 会立刻占用 OneOf 的唯一名额，但还要填写 Username。
template<typename R, typename Set, typename Children = typename R::Children>
struct Progress;

template<typename R, typename Set>
struct Progress<R, Set, List<>> {
    static constexpr bool enabled = R::template active<Set>;
    static constexpr bool started = R::Fields::template Filter<Set>::size != 0;
    static constexpr bool ready = !enabled || R::optional || started;
    static constexpr bool bundled = false;
    using Available = std::conditional_t<enabled && !started, typename R::Fields, List<>>;
};

template<typename R, typename Set, typename... Items>
struct Progress<R, Set, List<Items...>> {
    template<typename Child> using Sub = Progress<Child, Set>;

    // 只数直接子分支。一个 AllOf 即使已经填了多个字段，也只占一个名额。
    static constexpr std::size_t used =
        (std::size_t{0} + ... + std::size_t{Sub<Items>::started});
    static constexpr bool started = used != 0;
    static constexpr bool enabled = R::template active<Set>;

    static constexpr bool complete = [] {
        if constexpr (R::all)
            return (Sub<Items>::ready && ...);
        else
            return used >= R::minimum && used <= R::maximum &&
                   ((!Sub<Items>::started || Sub<Items>::ready) && ...);
    }();
    static constexpr bool ready = !enabled || (R::optional && !started) || complete;

    // 上限只限制新分支。已开始的分支仍然可以补全必选项或填写可选项。
    template<typename Child>
    using Open = std::conditional_t<
        enabled && (Sub<Child>::started || used < R::maximum),
        typename Sub<Child>::Available, List<>>;
    using Available = Join<Open<Items>...>;

    // 单选普通字段依旧直接传给工厂，单选一个复合分支时保留 Selection。
    static constexpr bool bundled = R::all || R::maximum > 1 ||
        ((Sub<Items>::started && Sub<Items>::bundled) || ...);
};

template<typename R, typename Set>
struct View : Progress<R, Set> {
    using Picked = typename R::Fields::template Filter<Set>;

    template<typename Data, typename... Ts>
    static constexpr decltype(auto) argument(Data& data, List<Ts...>) {
        if constexpr (sizeof...(Ts) == 0) {
            return Omitted{};
        } else if constexpr (!Progress<R, Set>::bundled) {
            static_assert(sizeof...(Ts) == 1);
            return (std::get<Ts>(std::move(data)), ...);
        } else {
            return Selection<Ts...>{std::get<Ts>(std::move(data))...};
        }
    }
};

template<typename Self, typename Field>
struct SetterBase {
protected:
    [[nodiscard]] constexpr auto set(Field&& field) {
        return static_cast<Self&&>(*this).put(std::move(field));
    }
};

template<typename Self, typename Fields>
struct Setters {};
template<typename Self, typename... Fields>
struct Setters<Self, List<Fields...>> : Fields::template Mixin<Self>... {};

template<typename Self, bool Ready>
struct Finish {};
template<typename Self>
struct Finish<Self, true> {
    [[nodiscard]] constexpr decltype(auto) build() && {
        return static_cast<Self&&>(*this).finish();
    }
};

template<typename... Rules>
struct Schema {
    using All = Join<typename Rules::Fields...>;
    static_assert(All::unique, "Each field must occur only once across all branches");
    using Keys = Join<typename Rules::Triggers...>;
    static_assert(Keys::template Filter<All, false>::size == 0,
                  "A trigger must be a field of this factory");
    template<typename Set>
    using Available = std::conditional_t<All::unique,
        Join<typename View<Rules, Set>::Available...>, List<>>;
};

template<auto Factory, typename Set, typename... Rules>
class State final
    : public Setters<State<Factory, Set, Rules...>,
                     typename Schema<Rules...>::template Available<Set>>,
      public Finish<State<Factory, Set, Rules...>, (View<Rules, Set>::ready && ...)> {
    template<auto, typename, typename...> friend class State;
    template<typename, typename> friend struct SetterBase;
    template<typename, bool> friend struct Finish;

    using Layout = Schema<Rules...>;
    using All = typename Layout::All;
    typename Set::template As<std::tuple> data_;

    template<typename... Values>
    constexpr explicit State(std::in_place_t, Values&&... values)
        : data_(std::forward<Values>(values)...) {}

    template<typename T, typename Field>
    constexpr auto&& take(Field& incoming) {
        if constexpr (std::is_same_v<T, Field>) return std::move(incoming);
        else return std::get<T>(std::move(data_));
    }

    // 按字段声明顺序存储，调用顺序不同的路径会合并成同一个类型。
    template<typename Field>
    constexpr auto put(Field&& field) && {
        using Available = typename Layout::template Available<Set>;
        static_assert(Available::template has<Field>, "This setter is unavailable");
        using NextSet = typename All::template Filter<Join<Set, List<Field>>>;
        return [this, &field]<typename... Ts>(List<Ts...>) {
            using Next = State<Factory, NextSet, Rules...>;
            return Next(std::in_place, take<Ts>(field)...);
        }(NextSet{});
    }

    template<typename R>
    constexpr decltype(auto) argument() {
        using V = View<R, Set>;
        return V::argument(data_, typename V::Picked{});
    }

    constexpr decltype(auto) finish() && {
        // 直接在同一完整表达式中调用。引用临时 Selection 的 Tuple 不得另存。
        return std::apply(Factory, std::forward_as_tuple(argument<Rules>()...));
    }

public:
    constexpr State() requires (Set::size == 0) = default;
};

// 只在 decltype 中取签名，不实际调用以 OneOf 为参数的工厂。
// 模板调用运算符显式写出返回类型，可避免为推导返回类型而实例化函数体。
template<auto Factory>
consteval auto signature() {
    using F = std::remove_cv_t<decltype(Factory)>;
    if constexpr (std::is_pointer_v<F>)
        return std::type_identity<F>{};
    else if constexpr (requires { &F::operator(); })
        return std::type_identity<decltype(&F::operator())>{};
    else
        return std::type_identity<decltype(&F::template operator()<>)>{};
}

template<auto Factory, typename R, typename... Args>
auto initial(R (*)(Args...)) -> State<Factory, List<>, Slot<Args>...>;

template<auto Factory, typename R, typename C, typename... Args>
auto initial(R (C::*)(Args...) const) -> State<Factory, List<>, Slot<Args>...>;

} // namespace detail

template<auto Factory>
using BuilderImpl = decltype(detail::initial<Factory>(
    std::declval<typename decltype(detail::signature<Factory>())::type>()));

} // namespace typestate_builder

// 每个参数有独立的类型标识。可变参数允许带逗号的值类型。
#define TYPESTATE_BUILDER_FIELD(Name, method, ...)                                   \
    struct Name {                                                                \
        using ValueType = __VA_ARGS__;                                           \
        ValueType value;                                                         \
        template<typename Self>                                                  \
        struct Mixin : ::typestate_builder::detail::SetterBase<Self, Name> {           \
            [[nodiscard]] constexpr auto method(ValueType v) && {                \
                return this->set(Name{std::move(v)});                             \
            }                                                                    \
        };                                                                       \
    }
