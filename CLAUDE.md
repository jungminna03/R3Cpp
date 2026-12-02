# CLAUDE.md

R3Cpp: a header-only C++20 port of Cysharp/R3 with the UniTask async model, for single-threaded game loops.
Public repository (github.com/jungminna03/R3Cpp). Developed together with the owner's games (Project Arimu, arimu-cpp-framework).

## Rules (owner decisions, 2026-12-02)

- **The public interface must match R3 / UniTask exactly** — same names, same parameters (in order), same behavior.
  When C++ cannot spell the C# form, use the fixed rules in `docs/API_MAPPING.md` (static class → `Observable<>::X`,
  property → `X()` / `X(value)`, static readonly field → static constant, `Exception` → `std::exception_ptr` ...).
  Never invent a different name for something R3 has. C++-only additions are listed in `docs/API_MAPPING.md`.
- **The internals are free to change** to become faster and safer. Measure with the built-in benchmark and self-check
  (`R3::Diagnostics`), and keep improving them while the games are being developed.
- **Every change must be checked with:**
  1. a build (Debug, MSVC: `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build`), with 0 warnings at /W4;
  2. the built-in diagnostics: run something that calls `R3::Diagnostics::Start()` (the `R3CppTests` "Diagnostics*" case or the
     console example) and read the report `.txt` — self-check all PASS, no leaks, no recorded errors, and benchmark changes
     vs the last run explained (look at `R3CppBenchmarkHistory.txt`).
  Other tests (the doctest unit tests) may be skipped when there is no time, but these two never.
- When a bug is found while using R3Cpp in a game, add a self-check scenario to `Diagnostics::RunSelfCheck()` that would have caught it.
- Keep `README.md` (English), `README.ko.md`, `README.ja.md` in sync. The "why" section must keep its meaning:
  the owner made exe-unity-framework (https://github.com/jungminna03/exe-unity-framework), a Unity framework (R3 + UniTask) for building small games quickly;
  C++ had no UniTask-like async library, so R3 and the UniTask model were implemented in C++ with AI help, to make a C++
  version of exe-unity-framework.
- Credit Cysharp (R3, UniTask) and keep their MIT notices in `LICENSE`.

## Layout

```
include/R3.hpp                 umbrella (everything except the Siv3D adapter)
include/R3/                    Observable, Observer, Subject, ReactiveProperty, Disposable, CancellationToken,
                               FrameProvider, TimeProvider, ObservableSystem, Diagnostics, Siv3D (optional adapter)
include/R3/Tasks/              UniTask<T>, UniTaskCompletionSource, factories (Delay, Yield, WhenAll ...)
include/R3/Factories/          Observable<>::Return / EveryUpdate / Timer / Merge ...
include/R3/Operators/          Where / Select / Take / ... and FirstAsync / LastAsync / ToArrayAsync
include/R3/Internal/           diagnostics counters (DiagnosticsCore), report labels (DiagnosticsText, UTF-8 BOM)
tests/                         doctest unit tests
examples/console/              exe-style flow (MetaGame loop with co_await) without an engine
docs/API_MAPPING.md            C# → C++ rules and coverage
```

## Style

- English comments, tabs, Allman braces, `m_` members. Library code allocates through `Detail::MakeShared` (counted by diagnostics)
  and tags new object kinds with a `Detail::*Tag` base so they show up in the right memory category.
- Single-threaded: no locks. Anything that can call user code must survive re-entrancy (snapshot lists, keep-alive `shared_ptr`).
- Commit messages: `[ADD]`, `[FIX]`, `[REFACTOR]`, `[DOCS]` prefixes.
