// SPDX-License-Identifier: Apache-2.0
// 本例只构造配置，所有字符串视图均指向字符串字面量。
#include "builder_when_set.hpp"

#include <concepts>
#include <cstdint>
#include <iostream>
#include <string_view>

using typestate_builder::BuilderImpl;
using typestate_builder::Omitted;
using typestate_builder::OneOf;
using typestate_builder::Optional;
using typestate_builder::WhenSet;

class Endpoint {
    TYPESTATE_BUILDER_FIELD(IPv6, ipv6, std::string_view);
    TYPESTATE_BUILDER_FIELD(IPv4, ipv4, std::string_view);
    TYPESTATE_BUILDER_FIELD(Domain, domain, std::string_view);
    TYPESTATE_BUILDER_FIELD(DNS, dns, std::string_view);
    TYPESTATE_BUILDER_FIELD(Proxy, proxy, std::string_view);
    TYPESTATE_BUILDER_FIELD(ProxyPort, proxyPort, std::uint16_t);

    constexpr Endpoint(std::string_view h, std::string_view d,
                       std::string_view p, std::uint16_t port)
        : host(h), dns(d), proxy(p), proxyPort(port) {}

    struct Factory {
        template<typename H = OneOf<IPv6, IPv4, Domain>,
                 typename D = WhenSet<Domain, Optional<DNS>>,
                 typename P = Optional<Proxy>,
                 typename N = WhenSet<Proxy, Optional<ProxyPort>>>
        constexpr Endpoint operator()(H host, D dns, P proxy, N port) const {
            static_assert(std::same_as<D, Omitted> || std::same_as<H, Domain>);
            static_assert(std::same_as<N, Omitted> || std::same_as<P, Proxy>);

            Endpoint result{host.value, {}, {}, 0};
            if constexpr (std::same_as<D, DNS>) result.dns = dns.value;
            if constexpr (std::same_as<P, Proxy>) result.proxy = proxy.value;
            if constexpr (std::same_as<N, ProxyPort>) result.proxyPort = port.value;
            return result;
        }
    };

public:
    using Builder = BuilderImpl<Factory{}>;
    std::string_view host;
    std::string_view dns;  // 缺省时留空，由实际网络层选择解析方式
    std::string_view proxy;
    std::uint16_t proxyPort;  // 缺省时为 0
};

namespace checks {
template<typename T> concept HasDns = requires(T t) { std::move(t).dns("192.0.2.1"); };
template<typename T> concept HasPort = requires(T t) { std::move(t).proxyPort(8080); };
template<typename T> concept CanBuild = requires(T t) { std::move(t).build(); };

using B = Endpoint::Builder;
using V4 = decltype(B{}.ipv4("192.0.2.10"));
using V6 = decltype(B{}.ipv6("2001:db8::10"));
using Name = decltype(B{}.domain("example.org"));
using Resolved = decltype(B{}.domain("example.org").dns("192.0.2.1"));
using ViaProxy = decltype(B{}.proxy("proxy.example"));

static_assert(!HasDns<B> && !HasDns<V4> && !HasDns<V6>);
static_assert(HasDns<Name> && !HasDns<Resolved>);
static_assert(!CanBuild<B> && CanBuild<V4> && CanBuild<V6>);
static_assert(CanBuild<Name> && CanBuild<Resolved>);
static_assert(!HasPort<B> && !HasPort<Name> && HasPort<ViaProxy>);
static_assert(!HasDns<ViaProxy> && !CanBuild<ViaProxy>);
static_assert(!HasPort<decltype(B{}.proxy("p").proxyPort(8080))>);
static_assert(!HasDns<decltype(B{}.proxy("p").ipv4("192.0.2.10"))>);

// 两个独立条件可交错触发，只有各自的前置关系限制调用顺序。
using Order1 = decltype(B{}.domain("example.org").dns("192.0.2.1")
                           .proxy("proxy.example").proxyPort(8080));
using Order2 = decltype(B{}.proxy("proxy.example").domain("example.org")
                           .proxyPort(8080).dns("192.0.2.1"));
static_assert(std::same_as<Order1, Order2>);

constexpr auto plain = B{}.domain("example.org").build();
constexpr auto via = B{}.proxy("proxy.example").domain("example.org")
                        .proxyPort(8080).dns("192.0.2.1").build();
constexpr auto ip = B{}.ipv6("2001:db8::10").proxy("proxy.example").build();
static_assert(plain.dns.empty() && plain.proxy.empty());
static_assert(via.host == "example.org" && via.dns == "192.0.2.1");
static_assert(via.proxy == "proxy.example" && via.proxyPort == 8080);
static_assert(ip.dns.empty() && ip.proxy == "proxy.example" && ip.proxyPort == 0);
} // namespace checks

int main() {
    auto endpoint = Endpoint::Builder{}
        .domain("example.org")
        .dns("192.0.2.1")
        .build();
    std::cout << endpoint.host << "  DNS " << endpoint.dns << '\n';
}
