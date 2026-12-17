// SPDX-License-Identifier: Apache-2.0
#include "typestate_builder.hpp"
#include <concepts>
#include <iostream>
#include <string_view>

using namespace typestate_builder;

TYPESTATE_BUILDER_FIELD(IPv4, ipv4, std::string_view);
TYPESTATE_BUILDER_FIELD(IPv6, ipv6, std::string_view);
TYPESTATE_BUILDER_FIELD(Domain, domain, std::string_view);
TYPESTATE_BUILDER_FIELD(Proxy, proxy, std::string_view);
TYPESTATE_BUILDER_FIELD(DNS, dns, std::string_view);
TYPESTATE_BUILDER_FIELD(ProxyDNS, proxyDns, std::string_view);
TYPESTATE_BUILDER_FIELD(Interface, bindInterface, std::string_view);

// 使用字面量示范接口可见性。只构造配置，不实际联网。
struct Config {
    std::string_view host, proxy, dns, proxyDns, interfaceName;
};

constexpr auto create = []<
    typename H = OneOf<IPv4, IPv6, Domain>,
    typename P = Optional<Proxy>,
    typename D = WhenSet<Domain, Optional<DNS>>,
    typename PD = WhenAllSet<Domain, Proxy, Optional<ProxyDNS>>,
    typename I = WhenAnySet<IPv4, IPv6, Optional<Interface>>>
    (H host, P proxy, D dns, PD proxyDns, I iface) -> Config {
        Config result{host.value, {}, {}, {}, {}};
        if constexpr (std::same_as<P, Proxy>) result.proxy = proxy.value;
        if constexpr (std::same_as<D, DNS>) result.dns = dns.value;
        if constexpr (std::same_as<PD, ProxyDNS>) result.proxyDns = proxyDns.value;
        if constexpr (std::same_as<I, Interface>) result.interfaceName = iface.value;
        return result;
    };

using Builder = BuilderImpl<create>;
template<typename T> concept HasProxyDns = requires(T t) { std::move(t).proxyDns("dns"); };
template<typename T> concept HasInterface = requires(T t) { std::move(t).bindInterface("lo"); };

using OnlyDomain = decltype(Builder{}.domain("example.org"));
using OnlyProxy = decltype(Builder{}.proxy("p"));
using Both = decltype(Builder{}.proxy("p").domain("example.org"));
using V4 = decltype(Builder{}.ipv4("192.0.2.1"));
using V6 = decltype(Builder{}.ipv6("2001:db8::1"));

static_assert(!HasProxyDns<Builder> && !HasProxyDns<OnlyDomain> && !HasProxyDns<OnlyProxy>);
static_assert(HasProxyDns<Both>);
static_assert(std::same_as<Both, decltype(Builder{}.domain("example.org").proxy("p"))>);
static_assert(!HasInterface<Builder> && !HasInterface<OnlyDomain> && !HasInterface<Both>);
static_assert(HasInterface<V4> && HasInterface<V6>);
static_assert(!HasInterface<decltype(Builder{}.ipv4("192.0.2.1").bindInterface("lo"))>);

int main() {
    constexpr auto a = Builder{}.domain("example.org").proxy("proxy.example")
        .proxyDns("192.0.2.53").build();
    constexpr auto b = Builder{}.ipv6("2001:db8::1").bindInterface("eth0").build();
    static_assert(a.proxyDns == "192.0.2.53" && a.dns.empty());
    static_assert(b.interfaceName == "eth0" && b.proxy.empty());
    std::cout << a.host << "  proxy DNS " << a.proxyDns << '\n'
              << b.host << "  interface " << b.interfaceName << '\n';
}
