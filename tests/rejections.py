"""GCC 编译失败用例。逐例核对失败原因，避免将无关的头文件错误当作预期失败。"""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parent.parent
CXX = os.environ.get("CXX", "g++")
prefix = r"""
#include "stable_builder.hpp"
using namespace typestate_builder;
TYPESTATE_BUILDER_FIELD(A,a,int);
TYPESTATE_BUILDER_FIELD(B,b,int);
TYPESTATE_BUILDER_FIELD(C,c,int);
TYPESTATE_BUILDER_FIELD(D,d,int);
TYPESTATE_BUILDER_FIELD(E,e,int);
"""
auth = "OneOf<AllOf<A,B>, C, AllOf<D,E>>"
choose = "Choose<1,3,A,B,C,D>"
tests = [
    (auth, ".a(1).build()", "build"),
    (auth, ".a(1).a(2)", "a"),
    (auth, ".a(1).c(2)", "c"),
    (auth, ".c(1).d(2)", "d"),
    (auth, ".e(1).b(2)", "b"),
    (choose, ".build()", "build"),
    (choose, ".a(1).c(2).d(3).b(4)", "b"),
    ("Exactly<3,A,B,C,D>", ".a(1).b(2).build()", "build"),
    ("A,WhenSet<A,Optional<B>>", ".b(1)", "b"),
    ("Optional<A>,Optional<B>,WhenAllSet<A,B,C>", ".a(1).c(3)", "c"),
    ("Optional<A>,Optional<B>,WhenAnySet<A,B,C>", ".a(1).build()", "build"),
    ("AllOf<Optional<A>,WhenSet<A,OneOf<B,C>>>", ".a(1).build()", "build"),
    ("Choose<0,0,A,B>", ".a(1)", "a"),
    ("Choose<2,1,A,B>", "", "Choose requires Min <= Max"),
    ("Choose<1,3,A,B>", "", "Choose Max exceeds field count"),
    ("OneOf<A,AllOf<A,B>>", "", "Each field must occur only once"),
    ("OneOf<A,WhenSet<E,B>>", "", "A trigger must be a field"),
]
for mode in ["BuilderImpl", "StableBuilderImpl"]:
    for rule, call, expected in tests:
        # 只有以下两组用例包含多个顶层工厂参数。
        if rule.startswith("A,WhenSet"):
            args = "typename T = WhenSet<A,Optional<B>>"
            params = "A,T"
        elif rule.startswith("Optional<A>,Optional<B>,"):
            args = "typename X=Optional<A>,typename Y=Optional<B>,typename Z=" + rule.split(",", 2)[-1]
            params = "X,Y,Z"
        else:
            args, params = "typename T=" + rule, "T"
        code = prefix + f"constexpr auto f=[]<{args}>({params})->int{{return 1;}};\n"
        code += f"auto bad={mode}<f>{{}}{call};"
        run = subprocess.run([CXX, "-std=c++20", "-fsyntax-only", "-I", str(ROOT / "include"), "-x", "c++", "-"],
                             input=code, text=True, capture_output=True, env={**os.environ, "LC_ALL":"C"})
        needle = f"has no member named '{expected}'" if call else expected
        if not run.returncode or needle not in run.stderr:
            raise SystemExit(f"{mode} {rule} {call}\n{run.stderr}")
    print(mode, len(tests), "expected rejections")
