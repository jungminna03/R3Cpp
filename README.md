# R3Cpp

🌏 **English** · [한국어](README.ko.md) · [日本語](README.ja.md)

A C++20 port of **[Cysharp/R3](https://github.com/Cysharp/R3)** (Reactive Extensions) with the
**[Cysharp/UniTask](https://github.com/Cysharp/UniTask)** async model, for single-threaded game loops.
Header-only. Same names and behavior as R3, so C# code translates line by line.

> This is an **unofficial** port. All credit for the design goes to Cysharp's R3 and UniTask (MIT).

## Why I made this

I made **[exe-unity-framework](https://github.com/jungminna03/exe-unity-framework)**, a Unity framework for building small games quickly, on top of R3 + UniTask.
What makes it fast is its structure: the game flow is written top to bottom with `await`, and input arrives as reactive
streams that you turn into values and pick from.

I wanted to make games in C++ ([Siv3D](https://github.com/Siv3D/OpenSiv3D)) the same way, but C++ had no async library
like UniTask that runs on a game loop. So I implemented R3 and the UniTask model in C++ myself, with the help of AI,
to build a C++ version of exe-unity-framework.

## What it looks like

```cpp
#include <R3.hpp>
using namespace std::chrono_literals;

// The flow reads top to bottom: wait for the first of two inputs, as a value.
R3::UniTask<SceneResult> RunTitle(Input& input, R3::CancellationToken ct)
{
    co_return co_await R3::Observable<>::Merge(
        input.Submit.Select([](R3::Unit) { return SceneResult::Ingame; }),
        input.Cancel.Select([](R3::Unit) { return SceneResult::Quit; })).FirstAsync(ct);
}

R3::UniTask<> RunIngame(R3::CancellationToken ct)
{
    co_await R3::UniTask<>::Delay(1.5s, ct);   // frame/time-driven, no threads
    co_await R3::UniTask<>::DelayFrame(10, ct);
}

// Reactive values
R3::ReactiveProperty<int> hp{ 100 };
hp.Where([](int x) { return x <= 0; }).Subscribe([](int) { /* game over */ }).AddTo(bag);
hp.Value(80);  // C#: hp.Value = 80
```

| C# (R3 / UniTask) | C++ (R3Cpp) |
|---|---|
| `Observable.Return(1)` | `Observable<>::Return(1)` |
| `source.Where(x => x > 0).Subscribe(x => ...)` | `source.Where([](int x) { return x > 0; }).Subscribe([](int x) { ... })` |
| `rp.Value = 1;` / `rp.Value` | `rp.Value(1);` / `rp.Value()` |
| `await UniTask.Delay(t, cancellationToken: ct);` | `co_await UniTask<>::Delay(t, ct);` |
| `.AddTo(ref bag)` | `.AddTo(bag)` |

Full rules: [docs/API_MAPPING.md](docs/API_MAPPING.md).

## Features

- **Observable / Observer / Subject / BehaviorSubject / ReactiveProperty** with R3 semantics: errors in `OnNext` do not stop the
  stream (`OnErrorResume`), only `OnCompleted(Result)` ends it.
- **Operators**: `Where`, `Select`, `Do`, `Take`, `Skip`, `TakeWhile`, `SkipWhile`, `TakeUntil`, `DistinctUntilChanged`, `Scan`,
  `Pairwise`, `Prepend`, `Merge`, `ThrottleFirst(Frame)`, `Debounce(Frame)`, `DelayFrame`, ...
- **Frame / time providers**: `EveryUpdate`, `TimerFrame`, `IntervalFrame`, `Timer`, `Interval` run on a `FrameProvider` /
  `TimeProvider` that **you drive from your game loop** (no threads).
- **UniTask<T>**: C++20 coroutines — `Yield`, `NextFrame`, `DelayFrame`, `Delay`, `WaitUntil`, `WhenAll`, `WhenAny`, `Forget`,
  cancellation with `CancellationToken`, and `FirstAsync` / `LastAsync` / `ToArrayAsync` to await streams.
- **Built-in diagnostics** (below): self-check, benchmark, memory / speed / safety counters, readable `.txt` report.
- Header-only, C++20, no dependencies. Tested with MSVC (Visual Studio 2026).

## Getting started

### CMake (FetchContent)

```cmake
include(FetchContent)
FetchContent_Declare(R3Cpp
    GIT_REPOSITORY https://github.com/jungminna03/R3Cpp.git
    GIT_TAG        v0.1.2)
FetchContent_MakeAvailable(R3Cpp)
target_link_libraries(YourGame PRIVATE R3Cpp::R3Cpp)
```

`add_subdirectory(R3Cpp)` and `find_package(R3Cpp)` (after `cmake --install`) also work.

### Drive it from your game loop

```cpp
auto frame = std::make_shared<R3::ManualFrameProvider>();
auto time  = std::make_shared<R3::ManualTimeProvider>();
R3::ObservableSystem::DefaultFrameProvider(frame);
R3::ObservableSystem::DefaultTimeProvider(time);
R3::Diagnostics::Start();          // optional (on by default in Debug)

while (running)
{
    time->Advance(deltaSeconds);   // timers fire
    frame->Advance();              // EveryUpdate, DelayFrame, UniTask::Yield ...
    ...
}
```

### Siv3D

```cpp
#include <Siv3D.hpp>
#include <R3/Siv3D.hpp>

void Main()
{
    R3::Siv3D::Setup();                 // providers + diagnostics
    while (System::Update())
    {
        R3::Siv3D::Update();            // time += Scene::DeltaTime(), then one frame
        ...
    }
    R3::Siv3D::Shutdown();              // release providers, write the report
}
```

## Built-in diagnostics

R3Cpp checks itself while your game runs and writes a readable report.

- **On by default in Debug, off in Release.** Override with `R3::DiagnosticsOptions{ .enabled = true / false }`.
- At `Diagnostics::Start()`: runs a **self-check** (R3 behavior + leak checks) and a **benchmark**.
- While running: counts **R3 memory** (alive / peak objects and exact bytes per category), **speed** (cost per frame, timers,
  `OnNext` calls) and **safety** (unhandled / unobserved exceptions, use of disposed objects).
- At exit (or `Diagnostics::Stop()`): writes `R3CppReport.txt`. Benchmarks are appended to `R3CppBenchmarkHistory.txt`
  and the report shows the change vs the last run. Report language: English / 한국어 / 日本語.

```
[1] Summary
  Self-check     : PASS 14 / 14
  Safety         : OK (no errors recorded)
  Memory         : 3.2 KB / 48.7 KB (alive now / peak)
  Leak check     : OK: no R3 objects alive
...
[6] Benchmark (run at Start)
  Case                                      Time   Throughput   Peak mem   vs last run
  Subject.OnNext (1 subscriber)          3.71 ms     2.69 M/s      304 B   +4.1%
```

## Status

v0.1.0 covers the core of R3 and UniTask that a game flow needs. The interface follows R3 exactly; the internals keep
getting faster and safer, guided by the built-in benchmark and self-check. See the coverage table in
[docs/API_MAPPING.md](docs/API_MAPPING.md).

- Single-threaded by design (the game loop thread).
- No GC: keep subscriptions in a `DisposableBag` (it disposes itself when destroyed).

## Build & test

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

## License

MIT. R3Cpp is a port of Cysharp/R3 and follows the UniTask model; their copyright notices are kept in [LICENSE](LICENSE).
