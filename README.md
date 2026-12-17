# TypeState Builder

**English** · [简体中文](README.zh_CN.md)

**Catch invalid builder calls at compile time.** TypeState Builder is a header-only C++20 library that encodes the fields you have set in the builder’s type. Each setter returns a new type. A used setter disappears, choosing a branch hides its alternatives, and `build()` appears when the active rules are satisfied.

For example, a domain name can take a DNS override. An IPv4 address has no `dns()` method.

```cpp
auto byName = Builder{}.domain("example.org").dns("192.0.2.53").build();
auto byIP   = Builder{}.ipv4("192.0.2.8").build();

// Builder{}.build();                         // Missing host
// Builder{}.ipv4("192.0.2.8").dns("x");      // No dns() on this branch
// Builder{}.domain("a").domain("b");         // No second domain()
```

## Quick start

Copy [typestate_builder.hpp](include/typestate_builder.hpp) into your project, or add [include/](include/) to the compiler's search path. The default builder needs only this header and the C++ standard library.

The following program is also available as [quickstart.cpp](examples/quickstart.cpp).

```cpp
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
```

Run it from the repository root with GCC. The checks happen at compile time, so a successful run is silent.

```sh
g++ -std=c++20 -Iinclude examples/quickstart.cpp -o quickstart
./quickstart
```

To compile with MSVC, run these commands from a Visual Studio Developer Command Prompt.

```bat
cl /std:c++20 /permissive- /utf-8 /EHsc /Iinclude examples\quickstart.cpp /Fe:quickstart.exe
quickstart.exe
```

The example uses string literals. If a field holds a view or pointer, its backing storage must outlive every use of the result.

## Defining a builder

1. Declare each field with `TYPESTATE_BUILDER_FIELD(Tag, method, ValueType)`. Separate tags keep two fields of the same value type distinct.
2. Write a factory that takes fields by value in the desired argument order. Use a function pointer for plain fields, or a captureless lambda or function object with a single `const` call operator. For rules, give the operator's template parameters defaults and write the return type explicitly.
3. Pass the factory to `BuilderImpl<create>`. A factory nested inside the target class can call a private constructor, as in [Cuboid](examples/cuboid.hpp).

The factory’s default template arguments describe the rules. When you call `build()`, the compiler deduces the actual argument types from the fields you selected. Two legal call orders that select the same fields produce the same builder type.

### Rule reference

| Rule | Effect |
| --- | --- |
| `A` | Require field A once. |
| `Optional<A>` | Allow A to be omitted. |
| `OneOf<A, B>` | Select exactly one branch. |
| `AllOf<A, B>` | Satisfy both rules, including their own conditions and optionality. |
| `Exactly<3, L, W, H, V>` | Select any three of the four fields. |
| `Choose<1, 3, A, B, C, D>` | Select one to three direct branches, inclusive. |
| `WhenSet<A, B>` | Expose B after setting A. B then becomes required. |
| `WhenAllSet<A, B, Optional<C>>` | Expose optional C after both A and B are set. |
| `WhenAnySet<A, B, C>` | Expose and require C as soon as either A or B is set. |

The last argument of a conditional rule is its target. Conditions inspect which fields were set, including fields set to `false` or zero. Enabling a required field can temporarily remove `build()`. Check value-dependent constraints in the factory.

### Nested branches

```cpp
using Auth = OneOf<
    AllOf<Username, Password>,
    Token,
    AllOf<Certificate, PrivateKey>
>;
```

Calling `password()` first commits to the first branch. The only remaining setter in that group is `username()`. Calling `token()` first completes the group immediately.

A branch counts toward the upper bound as soon as you start it. You must finish every started branch before building. For example, in `Choose<2, 2, AllOf<A, B>, C, AllOf<D, E>>`, setting A and D leaves only B and E available. Wrapping the whole group in `Optional` allows skipping it entirely.

### Factory arguments

| Selection | Factory receives |
| --- | --- |
| Omitted or inactive rule | `Omitted` |
| Single field, including a plain `OneOf` branch | Its tag object, with the value in `.value` |
| Populated `AllOf` or a group with an upper bound greater than one | `Selection<Fields...>`, flattened in declaration order |

For a selection `S values`, use `S::size`, `if constexpr (S::template has<Height>)`, and `values.template get<Height>()`. To move out a resource, use `std::move(values).template get<Payload>()`. Return a result that outlives the factory's temporary arguments.

Each input tag must occur only once across the rule tree. Triggers may reference a tag multiple times. Give each field a distinct setter name. The library checks bounds, duplicate fields and unknown triggers. Some impossible conditions, such as waiting for two mutually exclusive fields, can remain dormant without a diagnostic.

## Storage and ownership

Setters and `build()` consume rvalues. Continue from a named intermediate with `std::move(partial).build()` or `std::move(partial).dns("192.0.2.53")`.

| Builder | Storage | Intermediate states |
| --- | --- | --- |
| `BuilderImpl<create>` | Stores selected fields inline. No heap allocation by the builder itself. | Earlier fields move on each step. Copyable when the stored fields are copyable. |
| `StableBuilderImpl<create>` | [stable_builder.hpp](include/stable_builder.hpp) reserves one heap pool for all candidates. | Move-only. Transitions transfer ownership without moving earlier fields. |

Start with the inline builder. Consider stable storage for long chains with expensive moves. **Do not reuse a state that has transferred its pool.** Accessing the transferred pool calls `std::terminate()`. Both strategies support C++20 constant evaluation when the whole chain fits in one constant expression.

See the [benchmark report](docs/benchmarks.md) for measured moves, allocations and compile costs.

## Examples and tests

| Source | What to look for |
| --- | --- |
| [Window](examples/builder_demo.cpp) | Private factory, optional title and mutually exclusive modes |
| [Authentication](examples/auth_demo.cpp) | Picking one of several multi-field branches |
| [Cuboid](examples/cuboid_demo.cpp) | Computing the missing measurement and checking numeric inputs |
| [Network](examples/network_demo.cpp) · [Combined conditions](examples/conditions_demo.cpp) | Enabling methods only after their prerequisites |
| [Tests](tests/) | Call permutations, nested groups, move-only resources and failure paths |

Each `.cpp` file has its own `main()`. With CMake 3.20 or later, build and run all examples and tests from the repository root.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

To use the library as a CMake subdirectory, place it under `external/typestate-builder` and link your existing target.

```cmake
add_subdirectory(external/typestate-builder)
target_link_libraries(my_app PRIVATE typestate_builder::typestate_builder)
```

The subdirectory build exposes only the interface target. For negative compilation tests, run `python3 tests/rejections.py` with GCC on Linux. This script checks the expected diagnostics for both storage strategies.

## License and contributions

TypeState Builder is available under the [Apache License 2.0](LICENSE). You can use, modify and sell the library under its terms. Using the library requires no CLA.

For pull requests, read the [contribution guide](CONTRIBUTING.md) and [CLA](CLA.md). You keep your copyright and allow the project owner to relicense your contribution, including under proprietary terms.

## Migrating from CRTP Builder

Use `typestate_builder.hpp`, namespace `typestate_builder` and `TYPESTATE_BUILDER_FIELD`. The old header, namespace, macro and CMake targets remain available for existing callers. Copy both headers if you use the old include path.

---

Designed by [WaterDrop39](https://github.com/WaterDrop39) and implemented by ChatGPT.
