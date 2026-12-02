# R3Cpp

🌏 [English](README.md) · **한국어** · [日本語](README.ja.md)

**[Cysharp/R3](https://github.com/Cysharp/R3)**(Reactive Extensions)를 C++20으로 옮기고,
**[Cysharp/UniTask](https://github.com/Cysharp/UniTask)**의 비동기 모델을 함께 담은 라이브러리입니다. 한 스레드에서 도는 게임 루프용입니다.
헤더만으로 이루어져 있고, 이름과 동작을 R3와 똑같이 맞춰서 C# 코드를 한 줄씩 그대로 옮길 수 있습니다.

> **비공식** 포트입니다. 설계의 공은 모두 Cysharp의 R3와 UniTask(MIT)에 있습니다.

## 만든 이유

소규모 게임을 빠르게 만들 수 있는 Unity 프레임워크 **[exe-unity-framework](https://github.com/jungminna03/exe-unity-framework)**를 R3 + UniTask 위에 만들었습니다.
빠르게 만들 수 있는 건 구조 덕분입니다. 게임 흐름은 `await`로 위에서 아래로 쓰고, 입력은 리액티브 스트림으로 받아서 값으로 바꾸고 고르면 됩니다.

같은 방식으로 C++([Siv3D](https://github.com/Siv3D/OpenSiv3D))에서도 게임을 만들고 싶었지만, C++에는 게임 루프로 돌아가는 UniTask 같은 비동기 라이브러리가 없었습니다.
그래서 AI의 도움을 받아 R3와 UniTask 모델을 C++로 직접 구현해서, exe-unity-framework의 C++판을 만들려고 합니다.

## 이렇게 씁니다

```cpp
#include <R3.hpp>
using namespace std::chrono_literals;

// 흐름은 위에서 아래로: 두 입력 중 먼저 온 것을 값으로 기다림
R3::UniTask<SceneResult> RunTitle(Input& input, R3::CancellationToken ct)
{
    co_return co_await R3::Observable<>::Merge(
        input.Submit.Select([](R3::Unit) { return SceneResult::Ingame; }),
        input.Cancel.Select([](R3::Unit) { return SceneResult::Quit; })).FirstAsync(ct);
}

R3::UniTask<> RunIngame(R3::CancellationToken ct)
{
    co_await R3::UniTask<>::Delay(1.5s, ct);   // 스레드 없이 프레임·시간으로 돎
    co_await R3::UniTask<>::DelayFrame(10, ct);
}

// 리액티브 값
R3::ReactiveProperty<int> hp{ 100 };
hp.Where([](int x) { return x <= 0; }).Subscribe([](int) { /* 게임 오버 */ }).AddTo(bag);
hp.Value(80);  // C#: hp.Value = 80
```

| C# (R3 / UniTask) | C++ (R3Cpp) |
|---|---|
| `Observable.Return(1)` | `Observable<>::Return(1)` |
| `source.Where(x => x > 0).Subscribe(x => ...)` | `source.Where([](int x) { return x > 0; }).Subscribe([](int x) { ... })` |
| `rp.Value = 1;` / `rp.Value` | `rp.Value(1);` / `rp.Value()` |
| `await UniTask.Delay(t, cancellationToken: ct);` | `co_await UniTask<>::Delay(t, ct);` |
| `.AddTo(ref bag)` | `.AddTo(bag)` |

옮기는 규칙 전체: [docs/API_MAPPING.md](docs/API_MAPPING.md)

## 기능

- **Observable / Observer / Subject / BehaviorSubject / ReactiveProperty**: R3와 같은 의미. `OnNext`에서 난 오류는 스트림을 멈추지 않고(`OnErrorResume`), `OnCompleted(Result)`만 스트림을 끝냅니다.
- **연산자**: `Where`, `Select`, `Do`, `Take`, `Skip`, `TakeWhile`, `SkipWhile`, `TakeUntil`, `DistinctUntilChanged`, `Scan`, `Pairwise`, `Prepend`, `Merge`, `ThrottleFirst(Frame)`, `Debounce(Frame)`, `DelayFrame` …
- **프레임 · 시간 프로바이더**: `EveryUpdate`, `TimerFrame`, `IntervalFrame`, `Timer`, `Interval`은 **게임 루프가 직접 돌리는** `FrameProvider` / `TimeProvider` 위에서 돕니다 (스레드 없음).
- **UniTask<T>**: C++20 코루틴. `Yield`, `NextFrame`, `DelayFrame`, `Delay`, `WaitUntil`, `WhenAll`, `WhenAny`, `Forget`, `CancellationToken`으로 취소, `FirstAsync` / `LastAsync` / `ToArrayAsync`로 스트림을 기다림.
- **내장 진단**(아래): 자체 점검, 벤치마크, 메모리 · 속도 · 안정성 카운터, 읽기 쉬운 `.txt` 리포트.
- 헤더 전용, C++20, 의존성 없음. MSVC(Visual Studio 2026)에서 테스트.

## 시작하기

### CMake (FetchContent)

```cmake
include(FetchContent)
FetchContent_Declare(R3Cpp
    GIT_REPOSITORY https://github.com/jungminna03/R3Cpp.git
    GIT_TAG        v0.1.1)
FetchContent_MakeAvailable(R3Cpp)
target_link_libraries(YourGame PRIVATE R3Cpp::R3Cpp)
```

`add_subdirectory(R3Cpp)`, `cmake --install` 뒤 `find_package(R3Cpp)`도 됩니다.

### 게임 루프에서 돌리기

```cpp
auto frame = std::make_shared<R3::ManualFrameProvider>();
auto time  = std::make_shared<R3::ManualTimeProvider>();
R3::ObservableSystem::DefaultFrameProvider(frame);
R3::ObservableSystem::DefaultTimeProvider(time);
R3::Diagnostics::Start();          // 선택 (디버그에서는 기본으로 켜짐)

while (running)
{
    time->Advance(deltaSeconds);   // 타이머 발동
    frame->Advance();              // EveryUpdate, DelayFrame, UniTask::Yield …
    ...
}
```

### Siv3D

```cpp
#include <Siv3D.hpp>
#include <R3/Siv3D.hpp>

void Main()
{
    R3::Siv3D::Setup();                 // 프로바이더 + 진단
    while (System::Update())
    {
        R3::Siv3D::Update();            // 시간 += Scene::DeltaTime(), 그다음 한 프레임
        ...
    }
    R3::Siv3D::Shutdown();              // 프로바이더 해제, 리포트 작성
}
```

## 내장 진단

R3Cpp는 게임이 도는 동안 스스로를 점검하고, 읽기 쉬운 리포트를 남깁니다.

- **디버그에서는 기본으로 켜지고, 릴리즈에서는 꺼집니다.** `R3::DiagnosticsOptions{ .enabled = true / false }`로 바꿀 수 있습니다.
- `Diagnostics::Start()` 때: **자체 점검**(R3 동작 + 누수 확인)과 **벤치마크**를 돌립니다.
- 도는 동안: **R3 메모리**(종류별 살아 있는 · 최대 객체 수와 정확한 바이트), **속도**(프레임당 비용, 타이머, `OnNext` 호출), **안정성**(처리 안 된 · 아무도 안 받은 예외, Dispose된 객체 사용)을 셉니다.
- 끝날 때(또는 `Diagnostics::Stop()`): `R3CppReport.txt`를 씁니다. 벤치마크는 `R3CppBenchmarkHistory.txt`에 쌓이고, 리포트에 지난 실행 대비 변화가 나옵니다. 리포트 언어: English / 한국어 / 日本語.

```
[1] 요약
  자체 점검      : 통과 14 / 14
  안정성         : 정상 (기록된 오류 없음)
  메모리         : 3.2 KB / 48.7 KB (지금 살아 있음 / 최대)
  누수 점검      : 정상: 살아 있는 R3 객체 없음
...
[6] 벤치마크 (Start 때 실행)
  항목                                       시간     처리량  최대 메모리   지난 실행 대비
  Subject.OnNext (1 subscriber)          3.71 ms   2.69 M/s       304 B   +4.1%
```

## 현재 상태

v0.1.0은 게임 흐름에 필요한 R3 · UniTask의 핵심을 담고 있습니다. 인터페이스는 R3를 그대로 따르고, 내부 구현은 내장 벤치마크와 자체 점검을 보며 계속 빠르고 안전하게 다듬습니다.
구현 범위는 [docs/API_MAPPING.md](docs/API_MAPPING.md)의 표를 보세요.

- 한 스레드(게임 루프 스레드)에서만 씁니다.
- GC가 없으니 구독은 `DisposableBag`에 넣으세요 (파괴될 때 스스로 정리합니다).

## 빌드 · 테스트

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

## 라이선스

MIT. R3Cpp는 Cysharp/R3를 옮긴 것이고 UniTask 모델을 따릅니다. 원본의 저작권 표시는 [LICENSE](LICENSE)에 남겨 두었습니다.
