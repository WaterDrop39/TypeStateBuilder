# TypeState Builder

[English](README.md) · **简体中文**

**在编译期发现不合法的构造调用。** TypeState Builder 是一个只需头文件的 C++20 库，用类型记录已经设置的字段。每次调用 Setter 都会返回一个新类型。已填写的字段会从接口中消失，选定分支后其他互斥分支也会消失。满足当前全部构造条件时，才会出现 `build()`。

以网络配置为例。选择域名后，可以指定 DNS 服务器。直接使用 IPv4 地址时，返回的类型里没有 `dns()`。

```cpp
auto byName = Builder{}.domain("example.org").dns("192.0.2.53").build();
auto byIP   = Builder{}.ipv4("192.0.2.8").build();

// Builder{}.build();                         // 尚未指定主机
// Builder{}.ipv4("192.0.2.8").dns("x");      // 这个分支没有 dns()
// Builder{}.domain("a").domain("b");         // 无法重复设置域名
```

## 快速开始

将 [typestate_builder.hpp](include/typestate_builder.hpp) 复制到项目中，或者将 [include/](include/) 加入头文件搜索路径。默认版本只依赖这一个头文件和 C++ 标准库。

下面是可以直接编译的完整程序，源码见 [quickstart.cpp](examples/quickstart.cpp)。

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

在仓库根目录使用 GCC 编译运行。示例通过 `static_assert` 在编译期完成检查，正常运行时没有输出。

```sh
g++ -std=c++20 -Iinclude examples/quickstart.cpp -o quickstart
./quickstart
```

使用 Visual Studio 时，在开发者命令提示符中执行以下命令。

```bat
cl /std:c++20 /permissive- /utf-8 /EHsc /Iinclude examples\quickstart.cpp /Fe:quickstart.exe
quickstart.exe
```

示例中的字符串都来自字面量。如果字段保存的是视图或指针，要确保底层数据在结果使用期间始终有效。

## 定义 Builder

1. 用 `TYPESTATE_BUILDER_FIELD(标签类型, 方法名, 值类型)` 声明字段。标签用于区分值类型相同的不同字段，例如同为 `int` 的宽和高。
2. 按期望的参数顺序写一个按值接收字段的工厂。普通字段可以配合函数指针使用。含规则的工厂可以用无捕获 Lambda，或只提供一个 `const` 调用运算符的函数对象。将规则写成模板参数的默认值，并显式指定返回类型。
3. 将工厂传给 `BuilderImpl<create>`。如果需要限制构造入口，可以像 [Cuboid](examples/cuboid.hpp) 一样，在目标类内部定义工厂并调用私有构造函数。

Builder 从默认模板参数中读取规则。实际构造时，编译器根据已选字段推导工厂的实参类型。只要最终选择的字段相同，不同的合法调用顺序就会得到相同的 Builder 类型。

### 规则速查

| 规则 | 含义 |
| --- | --- |
| `A` | 必须填写 A，且只能填写一次。 |
| `Optional<A>` | 可以省略 A。 |
| `OneOf<A, B>` | 两个分支恰好选一个。 |
| `AllOf<A, B>` | 同时满足两条子规则，保留各自的可选性和触发条件。 |
| `Exactly<3, L, W, H, V>` | 四个字段中恰好填写三个。 |
| `Choose<1, 3, A, B, C, D>` | 至少选一个直接子分支，最多选三个。 |
| `WhenSet<A, B>` | 设置 A 后才出现 B，此时 B 为必选。 |
| `WhenAllSet<A, B, Optional<C>>` | A、B 都设置后才出现可选的 C。 |
| `WhenAnySet<A, B, C>` | A、B 中任意一项设置后，C 即出现并成为必选。 |

条件规则的最后一个参数是要启用的目标。条件只检查是否调用过对应的 Setter，传入 `false` 或零也算设置过。启用新的必选项后，原本已有的 `build()` 可能暂时消失。需要判断具体数值的约束由工厂检查。

### 嵌套与互斥

```cpp
using Auth = OneOf<
    AllOf<Username, Password>,
    Token,
    AllOf<Certificate, PrivateKey>
>;
```

如果先调用 `password()`，就选中了第一条分支，组内只剩下 `username()` 可用。如果直接调用 `token()`，整组立即满足构造要求。

开始填写一个分支，就占用外层的一个名额。所有已开始的分支都必须填完才能构造。例如 `Choose<2, 2, AllOf<A, B>, C, AllOf<D, E>>` 在填写 A 和 D 后，只有 B 和 E 仍然可用。用 `Optional` 包裹整组则可以完全跳过这组参数。

### 工厂实际收到的类型

| 选择结果 | 工厂形参 |
| --- | --- |
| 未填写或尚未触发 | `Omitted` |
| 单个字段，包括 `OneOf` 中的普通字段分支 | 标签对象，通过 `.value` 读取值 |
| 已填写的 `AllOf` 分支，或上限大于一的非空多选组 | `Selection<Fields...>`，按声明顺序展平已选字段 |

对选择结果 `S values`，使用 `S::size` 读取数量，通过 `if constexpr (S::template has<Height>)` 判断是否包含高度，再用 `values.template get<Height>()` 取值。移动资源可写成 `std::move(values).template get<Payload>()`。返回结果时，避免保留指向工厂临时参数的引用。

每个输入标签在整个规则树里只能声明一次，作为触发条件时可以反复引用。不同字段应使用不同的方法名。库会检查数量上下界、重复字段和不存在的触发字段。某些矛盾条件仍可能永远不触发，例如同时等待两个互斥字段。

## 存储与所有权

Setter 和 `build()` 都接收右值。保存中间状态后，用 `std::move(partial).build()` 或 `std::move(partial).dns("192.0.2.53")` 继续调用。

| Builder | 存储方式 | 中间状态 |
| --- | --- | --- |
| `BuilderImpl<create>` | 内联存储已选字段，Builder 自身无需堆分配。 | 每一步都移动旧字段。已存字段均可复制时，状态可以复制。 |
| `StableBuilderImpl<create>` | 引入 [stable_builder.hpp](include/stable_builder.hpp)，每条链分配一个涵盖所有候选字段的存储池。 | 只能移动。切换状态时移交池的所有权，旧字段留在原位。 |

优先使用默认版。链较长或移动字段的成本很高时，可以考虑固定存储版。**不要再次使用已移交存储池的旧状态。** 访问已移交的池会调用 `std::terminate()`。两种策略都支持在同一次 C++20 常量求值中完成整个构造过程。

[基准报告](docs/benchmarks.zh_CN.md) 记录了移动次数、堆分配和编译开销。

## 示例与测试

| 源码 | 主要内容 |
| --- | --- |
| [窗口](examples/builder_demo.cpp) | 私有工厂、可选标题和互斥的窗口模式 |
| [身份验证](examples/auth_demo.cpp) | 在多个复合分支中选择一个 |
| [长方体](examples/cuboid_demo.cpp) | 根据三个已知量计算缺失量，并检查输入值 |
| [网络配置](examples/network_demo.cpp) · [组合条件](examples/conditions_demo.cpp) | 依赖满足后才开放对应方法 |
| [测试](tests/) | 调用顺序、嵌套分组、只能移动的资源和异常路径 |

每个 `.cpp` 都有独立的 `main()`。使用 CMake 3.20 或更高版本时，可以在仓库根目录统一编译并运行示例和测试。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

如果现有项目使用 CMake，可将本库放入 `external/typestate-builder`，再把接口库链接到已有的目标。

```cmake
add_subdirectory(external/typestate-builder)
target_link_libraries(my_app PRIVATE typestate_builder::typestate_builder)
```

作为子目录引入时，只会添加接口库。在 Linux 上使用 GCC 时，还可以运行 `python3 tests/rejections.py`，检查两种存储策略能否按预期拒绝非法调用。

## 许可与贡献

本项目采用 [Apache License 2.0](LICENSE)。遵守协议即可使用、修改和销售本库，使用者无需签署 CLA。

提交 PR 前请阅读[贡献指南](CONTRIBUTING.md)与[贡献者许可协议](CLA.md)。你保留著作权，并授权项目所有者以其他许可发布你的贡献，包括商业闭源许可。

## 从 CRTP Builder 迁移

新代码使用 `typestate_builder.hpp`、命名空间 `typestate_builder` 和宏 `TYPESTATE_BUILDER_FIELD`。旧头文件、命名空间、宏和 CMake 目标仍然可用。如沿用旧包含路径，请同时复制新旧两个头文件。

---

本项目由 [WaterDrop39](https://github.com/WaterDrop39) 设计，代码由 ChatGPT 编写。
