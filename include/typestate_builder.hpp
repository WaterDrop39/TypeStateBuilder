// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstddef>
#include <type_traits>
#include <utility>

namespace typestate_builder {

struct Omitted {};

namespace detail {

template<typename... Ts> struct List;

// 只在 decltype 里拼接类型列表。
template<typename... A, typename... B>
auto operator+(const List<A...>&, const List<B...>&) -> List<A..., B...>;

template<typename... Ts> auto asList(const List<Ts...>&) -> List<Ts...>;
template<typename... Lists>
using Join = decltype(asList((std::declval<List<>>() + ... + std::declval<Lists>())));

template<typename... Ts>
struct List {
    static constexpr std::size_t size = sizeof...(Ts);
    template<typename T>
    static constexpr bool has = (std::is_same_v<T, Ts> || ...);

    template<typename T>
    static constexpr std::size_t index = [] {
        constexpr bool same[] = {std::is_same_v<T, Ts>..., false};
        std::size_t i = 0;
        while (i < size && !same[i]) ++i;
        return i;
    }();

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
    template<typename Context> static constexpr bool enabled(const Context&) { return true; }
};

// 展开时仍保留规则树。Fields 用于确定字段的规范顺序。
template<typename T>
struct Leaf : Rule {
    using Children = List<>;
    using Tag = T;
    using Fields = List<T>;
    using Singles = Fields;
    template<typename F> static constexpr bool accepts = std::is_same_v<T, F>;
};

template<typename T>
using Slot = std::conditional_t<std::is_base_of_v<Rule, T>, T, Leaf<T>>;

template<typename T> struct Cell { T field; };

} // namespace detail

// 多字段分支与多选组共用同一种存储，只包含实际填写的字段。
template<typename... Fields>
class Selection : private detail::Cell<Fields>... {

public:
    static constexpr std::size_t size = sizeof...(Fields);
    template<typename T>
    static constexpr bool has = detail::List<Fields...>::template has<T>;

    constexpr explicit Selection(Fields&&... fields)
        : detail::Cell<Fields>{std::move(fields)}... {}

    template<typename T> requires has<T>
    constexpr decltype(auto) get() & { return (static_cast<detail::Cell<T>&>(*this).field.value); }

    template<typename T> requires has<T>
    constexpr decltype(auto) get() const & { return (static_cast<const detail::Cell<T>&>(*this).field.value); }

    template<typename T> requires has<T>
    constexpr decltype(auto) get() && { return (static_cast<detail::Cell<T>&&>(*this).field.value); }
};

template<std::size_t Min, std::size_t Max, typename... Candidates>
struct Choose : detail::Rule {
    static_assert(sizeof...(Candidates) > 0, "Choose needs at least one field");
    static_assert(Min <= Max, "Choose requires Min <= Max");
    static_assert(Max <= sizeof...(Candidates), "Choose Max exceeds field count");

    using Children = detail::List<detail::Slot<Candidates>...>;
    using Fields = detail::Join<typename detail::Slot<Candidates>::Fields...>;
    using Singles = std::conditional_t<Max == 1,
        detail::Join<typename detail::Slot<Candidates>::Singles...>, detail::List<>>;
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
    using Singles = detail::List<>;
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
    template<typename Context>
    static constexpr bool enabled(const Context& context) {
        return Slot<Target>::enabled(context) &&
            (All ? (context.template has<Keys>() && ...) : (context.template has<Keys>() || ...));
    }
};

// 与 WhenSet 的写法一致，最后一项是被启用的规则。
template<bool All, typename Keys, typename Head, typename... Tail>
struct ParseCondition : ParseCondition<All, Join<Keys, List<Head>>, Tail...> {};

template<bool All, typename... Keys, typename Target>
struct ParseCondition<All, List<Keys...>, Target> {
    static_assert(sizeof...(Keys) != 0, "Provide trigger fields followed by a rule");
    using type = Conditional<All, Target, Keys...>;
};
} // namespace detail

template<typename... Args>
using WhenAllSet = typename detail::ParseCondition<true, detail::List<>, Args...>::type;

template<typename... Args>
using WhenAnySet = typename detail::ParseCondition<false, detail::List<>, Args...>::type;

template<typename Trigger, typename Target>
using WhenSet = WhenAllSet<Trigger, Target>;

namespace detail {

// 每种工厂布局只生成一份规则求值代码。每个状态由 consteval 求出可见接口和完成标志。
// taken / visible 只参与编译期计算，不占 Builder 对象的空间。
template<typename... Rules>
struct Schema {
    using All = Join<typename Rules::Fields...>;
    using Keys = Join<typename Rules::Triggers...>;
    static_assert(All::unique, "Each field must occur only once across all branches");
    static_assert(Keys::template Filter<All, false>::size == 0,
                  "A trigger must be a field of this factory");

    struct Evaluation {
        bool taken[All::size + 1]{};
        bool visible[All::size + 1]{};
        bool ready = true;

        template<typename T>
        constexpr bool has() const { return taken[All::template index<T>]; }

        template<typename... Ts>
        constexpr bool started(List<Ts...>) const { return (has<Ts>() || ...); }

        template<typename R>
        constexpr bool visit() {
            if (!R::enabled(*this)) return true;
            if constexpr (R::Children::size == 0) {
                const auto i = All::template index<typename R::Tag>;
                visible[i] = !taken[i];
                return R::optional || taken[i];
            } else {
                return group<R>(typename R::Children{});
            }
        }

        template<typename R, typename... Children>
        constexpr bool group(List<Children...>) {
            const auto used = (std::size_t{0} + ... +
                std::size_t{started(typename Children::Fields{})});
            bool complete = true;
            // 即使前一个字段尚未填完，也必须继续收集后续 Setter。
            auto child = [&]<typename C>() {
                const bool picked = started(typename C::Fields{});
                if (!picked && used == R::maximum) return;
                const bool ok = visit<C>();
                if (R::all || picked) complete &= ok;
            };
            (child.template operator()<Children>(), ...);
            if (R::optional && used == 0) return true;
            if constexpr (R::all) return complete;
            else return complete && used >= R::minimum && used <= R::maximum;
        }
    };

    template<typename... Ts>
    static consteval Evaluation evaluate(List<Ts...>) {
        Evaluation e;
        ((e.taken[All::template index<Ts>] = true), ...);
        ((e.ready &= e.template visit<Rules>()), ...);
        return e;
    }

    template<typename Set>
    static constexpr auto status = evaluate(Set{});

    template<typename Set, typename... Fields>
    static auto visible(List<Fields...>) -> Join<std::conditional_t<
        status<Set>.visible[All::template index<Fields>], List<Fields>, List<>>...>;

    template<typename Set>
    using Available = std::conditional_t<All::unique, decltype(visible<Set>(All{})), List<>>;
};

// 每个字段只产生一个 Cell<T>。新字段直接构造到位，已有字段从前一状态移入。
template<typename... Fields>
struct FlatData : Cell<Fields>... {
    constexpr FlatData() requires (sizeof...(Fields) == 0) = default;

    template<typename T>
    constexpr T&& take() { return std::move(static_cast<Cell<T>&>(*this).field); }

    template<typename T, typename New, typename Old, typename V>
    static constexpr decltype(auto) source(Old& from, V&& v) {
        if constexpr (std::is_same_v<T, New>) return T{std::forward<V>(v)};
        else return from.template take<T>();
    }

    template<typename New, typename Old, typename V>
    constexpr FlatData(std::in_place_type_t<New>, Old& from, V&& v)
        : Cell<Fields>{source<Fields, New>(from, std::forward<V>(v))}... {}
};

struct Inline {
    template<typename, typename Set>
    using Data = typename Set::template As<FlatData>;
};

// 不再为每个 (Self, Field) 组合单独实例化一个 SetterBase。
struct Access {
    template<typename Field, typename Self, typename V>
    static constexpr auto set(Self&& self, V&& v) {
        return std::move(self).template put<Field>(std::forward<V>(v));
    }
};

// 兼容旧版中手写的 Mixin。宏生成的 Setter 不经过这条路径。
template<typename Self, typename Field>
struct SetterBase {
protected:
    [[nodiscard]] constexpr auto set(Field&& field) {
        return Access::set<Field>(static_cast<Self&&>(*this), std::move(field));
    }
};

template<typename Self, typename Fields>
struct Setters;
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

template<auto Factory, typename Storage, typename Set, typename... Rules>
class State final
    : public Setters<State<Factory, Storage, Set, Rules...>,
                     typename Schema<Rules...>::template Available<Set>>,
      public Finish<State<Factory, Storage, Set, Rules...>,
                    Schema<Rules...>::template status<Set>.ready> {
    template<auto, typename, typename, typename...> friend class State;
    friend struct Access;
    template<typename, bool> friend struct Finish;

    using Layout = Schema<Rules...>;
    using All = typename Layout::All;
    typename Storage::template Data<All, Set> data_;

    template<typename Field, typename Old, typename V>
    constexpr explicit State(std::in_place_type_t<Field> tag, Old& from, V&& v)
        : data_(tag, from, std::forward<V>(v)) {}

    template<typename Field, typename V>
    constexpr auto put(V&& v) && {
        static_assert(Layout::template status<Set>.visible[All::template index<Field>],
                      "This setter is unavailable");
        using NextSet = typename All::template Filter<Join<Set, List<Field>>>;
        using Next = State<Factory, Storage, NextSet, Rules...>;
        return Next(std::in_place_type<Field>, data_, std::forward<V>(v));
    }

    template<typename R, typename... Ts>
    constexpr decltype(auto) argument(List<Ts...>) {
        if constexpr (sizeof...(Ts) == 0) return Omitted{};
        else if constexpr ((R::Singles::template has<Ts> && ...)) {
            static_assert(sizeof...(Ts) == 1);
            return (data_.template take<Ts>(), ...);
        } else {
            return Selection<Ts...>{data_.template take<Ts>()...};
        }
    }

    // 直接展开实参，使 Selection 纯右值直接构造到按值接收的工厂形参中。
    constexpr decltype(auto) finish() && {
        return Factory(argument<Rules>(typename Rules::Fields::template Filter<Set>{})...);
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

template<auto Factory, typename Storage, typename R, typename... Args>
auto initial(R (*)(Args...)) -> State<Factory, Storage, List<>, Slot<Args>...>;

template<auto Factory, typename Storage, typename R, typename C, typename... Args>
auto initial(R (C::*)(Args...) const) -> State<Factory, Storage, List<>, Slot<Args>...>;

} // namespace detail

template<auto Factory>
using BuilderImpl = decltype(detail::initial<Factory, detail::Inline>(
    std::declval<typename decltype(detail::signature<Factory>())::type>()));

} // namespace typestate_builder

// 按值类型给出两个重载，保留隐式转换和花括号初始化，避免左值先复制再移动。
#define TYPESTATE_BUILDER_FIELD(Name, method, ...)                                  \
    struct Name {                                                               \
        using ValueType = __VA_ARGS__;                                          \
        ValueType value;                                                        \
        template<typename Self>                                                 \
        struct Mixin {                                                          \
            [[nodiscard]] constexpr auto method(ValueType&& v) && {             \
                return ::typestate_builder::detail::Access::set<Name>(                \
                    static_cast<Self&&>(*this), std::move(v));                  \
            }                                                                   \
            [[nodiscard]] constexpr auto method(const ValueType& v) &&          \
                requires std::is_copy_constructible_v<ValueType> {               \
                return ::typestate_builder::detail::Access::set<Name>(                \
                    static_cast<Self&&>(*this), v);                             \
            }                                                                   \
        };                                                                      \
    }

// Compatibility for clients of the original prototype.
namespace crtp_builder = typestate_builder;
#define CRTP_BUILDER_FIELD(...) TYPESTATE_BUILDER_FIELD(__VA_ARGS__)
