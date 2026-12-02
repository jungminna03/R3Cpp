# R3Cpp

🌏 [English](README.md) · [한국어](README.ko.md) · **日本語**

**[Cysharp/R3](https://github.com/Cysharp/R3)**(Reactive Extensions)を C++20 に移植し、
**[Cysharp/UniTask](https://github.com/Cysharp/UniTask)** の非同期モデルを組み合わせたライブラリです。シングルスレッドのゲームループ向けです。
ヘッダーオンリーで、名前と挙動を R3 と同じにしているので、C# のコードを一行ずつそのまま移せます。

> これは**非公式**の移植です。設計の功績はすべて Cysharp の R3 と UniTask(MIT)にあります。

## 作った理由

小規模なゲームを素早く作れる Unity 用フレームワーク **[exe-unity-framework](https://github.com/jungminna03/exe-unity-framework)** を R3 + UniTask の上に作りました。
素早く作れるのは構造のおかげです。ゲームの流れは `await` で上から下へ書き、入力はリアクティブストリームとして受け取って値に変え、選べばいいのです。

同じやり方で C++([Siv3D](https://github.com/Siv3D/OpenSiv3D))でもゲームを作りたかったのですが、C++ にはゲームループで動く UniTask のような非同期ライブラリがありませんでした。
そこで AI の力を借りて R3 と UniTask のモデルを C++ で自作し、exe-unity-framework の C++ 版を作ろうとしています。

## 使い方

```cpp
#include <R3.hpp>
using namespace std::chrono_literals;

// 流れは上から下へ: 2つの入力のうち先に来たものを値として待つ
R3::UniTask<SceneResult> RunTitle(Input& input, R3::CancellationToken ct)
{
    co_return co_await R3::Observable<>::Merge(
        input.Submit.Select([](R3::Unit) { return SceneResult::Ingame; }),
        input.Cancel.Select([](R3::Unit) { return SceneResult::Quit; })).FirstAsync(ct);
}

R3::UniTask<> RunIngame(R3::CancellationToken ct)
{
    co_await R3::UniTask<>::Delay(1.5s, ct);   // スレッドなし、フレーム・時間で進む
    co_await R3::UniTask<>::DelayFrame(10, ct);
}

// リアクティブな値
R3::ReactiveProperty<int> hp{ 100 };
hp.Where([](int x) { return x <= 0; }).Subscribe([](int) { /* ゲームオーバー */ }).AddTo(bag);
hp.Value(80);  // C#: hp.Value = 80
```

| C# (R3 / UniTask) | C++ (R3Cpp) |
|---|---|
| `Observable.Return(1)` | `Observable<>::Return(1)` |
| `source.Where(x => x > 0).Subscribe(x => ...)` | `source.Where([](int x) { return x > 0; }).Subscribe([](int x) { ... })` |
| `rp.Value = 1;` / `rp.Value` | `rp.Value(1);` / `rp.Value()` |
| `await UniTask.Delay(t, cancellationToken: ct);` | `co_await UniTask<>::Delay(t, ct);` |
| `.AddTo(ref bag)` | `.AddTo(bag)` |

移植ルールの全体: [docs/API_MAPPING.md](docs/API_MAPPING.md)

## 機能

- **Observable / Observer / Subject / BehaviorSubject / ReactiveProperty**: R3 と同じ意味。`OnNext` で起きたエラーはストリームを止めず(`OnErrorResume`)、`OnCompleted(Result)` だけがストリームを終わらせます。
- **オペレーター**: `Where`, `Select`, `Do`, `Take`, `Skip`, `TakeWhile`, `SkipWhile`, `TakeUntil`, `DistinctUntilChanged`, `Scan`, `Pairwise`, `Prepend`, `Merge`, `ThrottleFirst(Frame)`, `Debounce(Frame)`, `DelayFrame` …
- **フレーム・時間プロバイダー**: `EveryUpdate`, `TimerFrame`, `IntervalFrame`, `Timer`, `Interval` は**ゲームループが直接回す** `FrameProvider` / `TimeProvider` の上で動きます(スレッドなし)。
- **UniTask<T>**: C++20 コルーチン。`Yield`, `NextFrame`, `DelayFrame`, `Delay`, `WaitUntil`, `WhenAll`, `WhenAny`, `Forget`、`CancellationToken` によるキャンセル、`FirstAsync` / `LastAsync` / `ToArrayAsync` でストリームを待機。
- **組み込み診断**(下記): セルフチェック、ベンチマーク、メモリ・速度・安全性のカウンター、読みやすい `.txt` レポート。
- ヘッダーオンリー、C++20、依存なし。MSVC(Visual Studio 2026)でテスト済み。

## はじめに

### CMake (FetchContent)

```cmake
include(FetchContent)
FetchContent_Declare(R3Cpp
    GIT_REPOSITORY https://github.com/jungminna03/R3Cpp.git
    GIT_TAG        v0.1.2)
FetchContent_MakeAvailable(R3Cpp)
target_link_libraries(YourGame PRIVATE R3Cpp::R3Cpp)
```

`add_subdirectory(R3Cpp)`、`cmake --install` 後の `find_package(R3Cpp)` も使えます。

### ゲームループから回す

```cpp
auto frame = std::make_shared<R3::ManualFrameProvider>();
auto time  = std::make_shared<R3::ManualTimeProvider>();
R3::ObservableSystem::DefaultFrameProvider(frame);
R3::ObservableSystem::DefaultTimeProvider(time);
R3::Diagnostics::Start();          // 任意 (デバッグでは既定で有効)

while (running)
{
    time->Advance(deltaSeconds);   // タイマー発火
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
    R3::Siv3D::Setup();                 // プロバイダー + 診断
    while (System::Update())
    {
        R3::Siv3D::Update();            // 時間 += Scene::DeltaTime()、その後1フレーム
        ...
    }
    R3::Siv3D::Shutdown();              // プロバイダー解放、レポート出力
}
```

## 組み込み診断

R3Cpp はゲームの実行中に自分自身をチェックし、読みやすいレポートを残します。

- **デバッグでは既定で有効、リリースでは無効です。** `R3::DiagnosticsOptions{ .enabled = true / false }` で変更できます。
- `Diagnostics::Start()` 時: **セルフチェック**(R3 の挙動 + リーク確認)と**ベンチマーク**を実行します。
- 実行中: **R3 のメモリ**(種類別の生存・ピークのオブジェクト数と正確なバイト数)、**速度**(フレームあたりのコスト、タイマー、`OnNext` 呼び出し)、**安全性**(未処理・誰も受け取らなかった例外、Dispose 済みオブジェクトの使用)を数えます。
- 終了時(または `Diagnostics::Stop()`): `R3CppReport.txt` を書き出します。ベンチマークは `R3CppBenchmarkHistory.txt` に蓄積され、レポートに前回比が出ます。レポートの言語: English / 한국어 / 日本語。

```
[1] 概要
  セルフチェック : 合格 14 / 14
  安全性         : 正常 (記録されたエラーなし)
  メモリ         : 3.2 KB / 48.7 KB (現在 / ピーク)
  リークチェック : 正常: 生存中の R3 オブジェクトなし
...
[6] ベンチマーク (Start 時に実行)
  項目                                       時間   スループット  ピークメモリ   前回比
  Subject.OnNext (1 subscriber)          3.71 ms     2.69 M/s        304 B   +4.1%
```

## 現状

v0.1.0 はゲームの流れに必要な R3・UniTask の中核を含みます。インターフェースは R3 にそのまま従い、内部実装は組み込みのベンチマークとセルフチェックを見ながら、より速く安全に磨き続けます。
実装範囲は [docs/API_MAPPING.md](docs/API_MAPPING.md) の表を参照してください。

- シングルスレッド(ゲームループのスレッド)専用です。
- GC がないので、購読は `DisposableBag` に入れてください(破棄時に自動で片付けます)。

## ビルド・テスト

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

## ライセンス

MIT。R3Cpp は Cysharp/R3 の移植で、UniTask のモデルに従っています。元の著作権表示は [LICENSE](LICENSE) に残しています。
