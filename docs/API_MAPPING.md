# R3 (C#) → R3Cpp (C++) API mapping

R3Cpp keeps **the same names and the same behavior as [R3](https://github.com/Cysharp/R3)** (and the
[UniTask](https://github.com/Cysharp/UniTask) API for awaiting). Where C++ cannot spell the C# form, one fixed rule
below decides the C++ form, so C# code can be translated mechanically.

## Rules

| C# | C++ | Example |
|---|---|---|
| Namespaces `R3`, `Cysharp.Threading.Tasks`, `System.Threading` | `R3` | `R3::Observable<int>`, `R3::UniTask<>` |
| Static class `Observable.Xxx(...)` | `Observable<>::Xxx(...)` | `Observable.Return(1)` → `Observable<>::Return(1)` |
| Static class `UniTask.Xxx(...)` | `UniTask<>::Xxx(...)` | `UniTask.Delay(t, cancellationToken: ct)` → `UniTask<>::Delay(t, ct)` |
| Non-generic `UniTask` | `UniTask<>` (= `UniTask<void>`) | `async UniTask Foo()` → `UniTask<> Foo()` |
| `async` / `await` / `return` | C++20 coroutine `co_await` / `co_return` | `await x` → `co_await x` |
| Extension method `source.Op(...)` | member function `source.Op(...)` | `source.Where(f)` |
| Static readonly **field** | static constant, same name | `Result.Success` → `Result::Success`, `Disposable.Empty` → `Disposable::Empty`, `Unit.Default` → `Unit::Default`, `UniTask.CompletedTask` → `UniTask<>::CompletedTask` |
| **Property** get / set | getter `X()` / setter `X(value)` | `rp.Value = 1` → `rp.Value(1)`; `var v = rp.Value` → `auto v = rp.Value()`; `cts.Token` → `cts.Token()` |
| Static property get / set | static `X()` / `X(value)` | `ObservableSystem.DefaultFrameProvider = p` → `ObservableSystem::DefaultFrameProvider(p)` |
| `Action<T>` / `Func<...>` | any callable (lambda) | `Subscribe(x => ...)` → `Subscribe([](int x) { ... })` |
| `Exception` | `std::exception_ptr` | `OnErrorResume(Exception e)` → `OnErrorResume(std::exception_ptr e)` |
| `IDisposable` (returned) | `Disposable` (copyable handle) | `var d = s.Subscribe(...)` → `Disposable d = s.Subscribe(...)` |
| Class instance (`new Subject<int>()`) | value handle; copies refer to the same object | `var s = new Subject<int>()` → `Subject<int> s;` |
| `Observer<T>` passed around | `std::shared_ptr<Observer<T>>` | `Observable.Create<int>(o => ...)` → `Observable<>::Create<int>([](auto o) { o->OnNext(1); ... })` |
| `TState state` overloads (allocation-free lambdas) | not provided — capture in the lambda | `Where(state, (x, s) => ...)` → `Where([state](int x) { ... })` |
| Optional parameters that do not apply (`PlayerLoopTiming`, `ignoreTimeScale`, `cancelImmediately`, `configureAwait`) | dropped; remaining parameters keep their order | `UniTask.Yield(PlayerLoopTiming.Update, ct)` → `UniTask<>::Yield(ct)` |
| `TimeSpan` | `R3::TimeSpan` (= `std::chrono::duration<double>`); any chrono duration converts | `TimeSpan.FromSeconds(1.5)` → `1.5s` / `TimeSpan{ 1.5 }` |
| `(T Previous, T Current)` tuple | `PairwiseValue<T>` with the same field names | `x.Previous` → `x.Previous` |
| `Task<T>` / `ValueTask<T>` results (`FirstAsync` ...) | `UniTask<T>` | `await s.FirstAsync()` → `co_await s.FirstAsync()` |
| `T[]` / `List<T>` results | `std::vector<T>` | `ToArrayAsync()` |
| Event (`UniTaskScheduler.UnobservedTaskException += h`) | `std::function` slot you assign | `UniTaskScheduler::UnobservedTaskException = h;` |

### C++-only additions (not in R3)

- `R3::Diagnostics` — built-in self-check, benchmark and report (see README).
- `ManualFrameProvider` / `ManualTimeProvider` — providers you drive from any game loop (`FakeFrameProvider` / `FakeTimeProvider` are aliases, the R3 / .NET names).
- `R3/Siv3D.hpp` — Siv3D adapter (`R3::Siv3D::Setup()`, `Update()`, `EveryDown(input)`).
- `Observer<T>::OnSourceReleased()` — frees a subscription chain whose source was destroyed without completing (C# relies on the GC).
- `UniTask<T>::IsCompleted()` / `GetResult()`, `Subject<T>::ObserverCount()` — inspection helpers.
- `Observable<T>::Subscribe` also accepts `f()` for `Observable<Unit>`.

## Differences you should know

- **Single-threaded.** All of R3Cpp runs on the thread that drives the providers (the game loop). There are no locks.
- **Lifetime.** Like C#, dropping a `Disposable` does not unsubscribe. Unlike C#, there is no GC: keep subscriptions in a
  `DisposableBag` / `CompositeDisposable` (both dispose themselves when destroyed). A lambda that captures `this` must not
  outlive `this` — put its subscription in the owner's bag.
- **UniTask** is hot and keeps running when you drop it (C# semantics). Stop it with a `CancellationToken`.
  Local destructors run before the awaiter resumes (like C# `using` / `finally`).

## Coverage (v0.1.0)

| Area | Implemented | Not yet |
|---|---|---|
| Core | `Observable<T>`, `Observer<T>`, `Result`, `Unit`, `ObservableSystem` | `ObservableTracker` (use `R3::Diagnostics`) |
| Disposables | `Disposable` (`Create`, `Empty`, `Combine`), `CompositeDisposable`, `DisposableBag`, `SerialDisposable`, `SingleAssignmentDisposable`, `BooleanDisposable`, `CancellationDisposable`, `AddTo` | |
| Subjects | `Subject`, `BehaviorSubject`, `ReactiveProperty`, `ReadOnlyReactiveProperty` | `ReplaySubject`, `ReplayFrameSubject`, `ReactiveCommand`, `BindableReactiveProperty`, `SynchronizedReactiveProperty` |
| Factories | `Return`, `Empty`, `Never`, `Throw`, `Range`, `Create`, `Defer`, `EveryUpdate`, `Timer`, `TimerFrame`, `Interval`, `IntervalFrame`, `Merge` | `CombineLatest`, `Zip`, `ZipLatest`, `Concat`, `Race`, `FromEvent`, `FromAsync`, `EveryValueChanged`, `ReturnFrame`, `Repeat`, `ToObservable` |
| Operators | `Where`, `Select`, `Do`, `Take`, `Skip`, `TakeWhile`, `SkipWhile`, `TakeUntil` (observable / token), `DistinctUntilChanged`, `Scan`, `Pairwise`, `Prepend`, `Merge`, `AsObservable`, `AsUnitObservable`, `ThrottleFirst`, `ThrottleFirstFrame`, `Debounce`, `DebounceFrame`, `DelayFrame` | `SelectMany`, `Switch`, `Catch`, `Chunk`, `Delay`, `Timeout`, `ThrottleLast`, `WithLatestFrom`, `CombineLatest`, `Zip`, `Append`, `Distinct`, `OfType`, `Cast`, `Share` / `Publish` / `RefCount`, `SubscribeAwait`, `SelectAwait`, `WhereAwait`, ... |
| Async | `FirstAsync`, `FirstOrDefaultAsync`, `LastAsync`, `LastOrDefaultAsync`, `WaitAsync`, `ToArrayAsync` | `SingleAsync`, `CountAsync`, `AnyAsync`, `AllAsync`, `ForEachAsync`, `ToListAsync`, aggregates |
| UniTask | `UniTask<T>`, `UniTaskCompletionSource<T>`, `CompletedTask`, `FromResult`, `FromException`, `FromCanceled`, `Yield`, `NextFrame`, `DelayFrame`, `Delay`, `WaitUntil`, `WaitWhile`, `WaitUntilCanceled`, `WhenAll`, `WhenAny`, `Forget`, `AttachExternalCancellation`, `Preserve`, `UniTaskScheduler` | `UniTaskVoid`, `UniTask.Run`, `SwitchToThreadPool`, `ToUniTask` extensions, `Timeout`, `IUniTaskAsyncEnumerable` |
| Cancellation | `CancellationToken`, `CancellationTokenSource` (`Cancel`, `CreateLinkedTokenSource`, `Dispose`) | `CancelAfter` |
