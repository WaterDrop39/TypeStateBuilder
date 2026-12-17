// SPDX-License-Identifier: Apache-2.0
#include "typestate_builder.hpp"
#include <concepts>
#include <string_view>

using namespace typestate_builder;

TYPESTATE_BUILDER_FIELD(Domain, domain, std::string_view);
TYPESTATE_BUILDER_FIELD(IPv4, ipv4, std::string_view);
TYPESTATE_BUILDER_FIELD(DNS, dns, std::string_view);

struct Endpoint {
    std::string_view host;
    std::string_view dns;
};

constexpr auto create = []<
    typename Host = OneOf<Domain, IPv4>,
    typename Resolver = WhenSet<Domain, Optional<DNS>>>
    (Host host, Resolver resolver) -> Endpoint {
        Endpoint result{host.value, {}};
        if constexpr (std::same_as<Resolver, DNS>) result.dns = resolver.value;
        return result;
    };

using Builder = BuilderImpl<create>;

int main() {
    constexpr auto a = Builder{}.domain("example.org").dns("192.0.2.53").build();
    constexpr auto b = Builder{}.ipv4("192.0.2.8").build();
    static_assert(a.dns == "192.0.2.53" && b.dns.empty());
}
