// SPDX-License-Identifier: Apache-2.0
// 只演示参数组合。输入均为字面量，程序不联网，不输出凭据。
#include "typestate_builder.hpp"
#include <concepts>
#include <iostream>
#include <string_view>

namespace example {
using namespace typestate_builder;
TYPESTATE_BUILDER_FIELD(Username, username, std::string_view);
TYPESTATE_BUILDER_FIELD(Password, password, std::string_view);
TYPESTATE_BUILDER_FIELD(Token, token, std::string_view);
TYPESTATE_BUILDER_FIELD(Certificate, certificate, std::string_view);
TYPESTATE_BUILDER_FIELD(PrivateKey, privateKey, std::string_view);

using Auth = OneOf<
    AllOf<Username, Password>,
    Token,
    AllOf<Certificate, PrivateKey>
>;

// 展示工厂真正收到的类型。返回值保留具体分支，省去运行期类型判别。
inline constexpr auto makeAuth = []<typename T = Auth>(T selected) -> T {
    return selected;
};
using Builder = BuilderImpl<makeAuth>;

// 编译期检查每个状态真正提供的接口。
template<typename B> concept HasUser = requires(B b) { std::move(b).username("u"); };
template<typename B> concept HasPass = requires(B b) { std::move(b).password("p"); };
template<typename B> concept HasToken = requires(B b) { std::move(b).token("t"); };
template<typename B> concept HasCert = requires(B b) { std::move(b).certificate("c"); };
template<typename B> concept HasKey = requires(B b) { std::move(b).privateKey("k"); };
template<typename B> concept Ready = requires(B b) { std::move(b).build(); };

template<typename B>
constexpr bool matches(bool user, bool pass, bool token, bool cert, bool key, bool ready) {
    return HasUser<B> == user && HasPass<B> == pass && HasToken<B> == token
        && HasCert<B> == cert && HasKey<B> == key && Ready<B> == ready;
}

using U = decltype(Builder{}.username("u"));
using P = decltype(Builder{}.password("p"));
using T = decltype(Builder{}.token("t"));
using C = decltype(Builder{}.certificate("c"));
using K = decltype(Builder{}.privateKey("k"));
using UP = decltype(Builder{}.username("u").password("p"));
using CK = decltype(Builder{}.certificate("c").privateKey("k"));

static_assert(matches<Builder>(true, true, true, true, true, false));
static_assert(matches<U> (false, true,  false, false, false, false));
static_assert(matches<P> (true,  false, false, false, false, false));
static_assert(matches<C> (false, false, false, false, true,  false));
static_assert(matches<K> (false, false, false, true,  false, false));
static_assert(matches<T> (false, false, false, false, false, true));
static_assert(matches<UP>(false, false, false, false, false, true));
static_assert(matches<CK>(false, false, false, false, false, true));
static_assert(std::same_as<UP, decltype(Builder{}.password("p").username("u"))>);
static_assert(std::same_as<CK, decltype(Builder{}.privateKey("k").certificate("c"))>);

constexpr auto pair = Builder{}.username("u").password("p").build();
constexpr auto token = Builder{}.token("t").build();
constexpr auto cert = Builder{}.certificate("c").privateKey("k").build();
static_assert(std::same_as<decltype(pair), const Selection<Username, Password>>);
static_assert(std::same_as<decltype(token), const Token>);
static_assert(std::same_as<decltype(cert), const Selection<Certificate, PrivateKey>>);
static_assert(pair.get<Username>() == "u" && pair.get<Password>() == "p");
static_assert(token.value == "t");
static_assert(cert.get<Certificate>() == "c" && cert.get<PrivateKey>() == "k");
} // namespace example

int main() {
    using namespace example;
    constexpr auto first = Builder{}.password("p").username("u").build();
    constexpr auto second = Builder{}.privateKey("k").certificate("c").build();
    static_assert(first.get<Username>() == "u" && first.get<Password>() == "p");
    static_assert(second.get<Certificate>() == "c" && second.get<PrivateKey>() == "k");

    // 下面三种写法均无法编译。需要观察诊断时可逐行取消注释。
    // Builder{}.password("p").token("t");
    // Builder{}.privateKey("k").build();
    // Builder{}.token("t").username("u");

    std::cout << "All 5 legal orders across 3 branches passed.\n";
}
