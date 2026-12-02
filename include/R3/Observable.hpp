// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <concepts>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>
#include "R3/CancellationToken.hpp"
#include "R3/Disposable.hpp"
#include "R3/FrameProvider.hpp"
#include "R3/Observer.hpp"
#include "R3/Result.hpp"
#include "R3/Tasks/UniTask.hpp"
#include "R3/TimeProvider.hpp"
#include "R3/Unit.hpp"

namespace R3
{
	template <class T = Unit>
	class Observable;

	template <class T>
	class ReadOnlyReactiveProperty;

	// The element of Pairwise() (C#: the tuple (T Previous, T Current)). Supports structured bindings.
	template <class T>
	struct PairwiseValue
	{
		T Previous;
		T Current;

		friend bool operator==(const PairwiseValue&, const PairwiseValue&) = default;
	};

	// The polymorphic part of an observable (R3: abstract class Observable<T>). Derive from this and override
	// SubscribeCore to write your own source or operator, then wrap it: Observable<T>{ Detail::MakeShared<MySource>() }.
	template <class T>
	class ObservableBase : public std::enable_shared_from_this<ObservableBase<T>>, public Detail::ObservableTag
	{
	public:
		virtual ~ObservableBase() = default;

		Disposable Subscribe(std::shared_ptr<Observer<T>> observer)
		{
			const auto keepAlive = this->weak_from_this().lock();
			if (Detail::DiagnosticsEnabled())
			{
				++Detail::DiagnosticsData().subscribeCount;
			}
			try
			{
				Disposable subscription = SubscribeCore(observer);
				observer->m_sourceSubscription.Disposable(std::move(subscription));
				return Disposable{ std::move(observer) }; // the observer is the subscription (subscription chain)
			}
			catch (...)
			{
				observer->Dispose(); // when SubscribeCore failed, detach the caller's observer
				throw;
			}
		}

	protected:
		virtual Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) = 0;
	};

	namespace Detail
	{
		template <class T, class Selector>
		using SelectResultT = std::decay_t<std::invoke_result_t<Selector&, const T&>>;

		template <class T>
		struct IsObserverPtr : std::false_type {};

		template <class T>
		struct IsObserverPtr<std::shared_ptr<T>> : std::bool_constant<std::is_base_of_v<IDisposable, T>> {};
	}

	// R3 Observable<T> as a cheap, copyable handle (copies refer to the same source, like a C# reference).
	//   source.Where(...).Select(...).Subscribe(...)       operators are member functions (C#: extension methods)
	//   Observable<>::Return(1), Observable<>::EveryUpdate() static factories (C#: Observable.Return ...)
	template <class T>
	class Observable
	{
	public:
		using ValueType = T;

		Observable() noexcept = default;
		Observable(std::nullptr_t) noexcept {}

		template <class D>
			requires std::derived_from<D, ObservableBase<T>>
		Observable(std::shared_ptr<D> source) noexcept
			: m_source{ std::move(source) } {}

		const std::shared_ptr<ObservableBase<T>>& GetSource() const noexcept { return m_source; }
		explicit operator bool() const noexcept { return static_cast<bool>(m_source); }

		// ---- Subscribe ----

		Disposable Subscribe(std::shared_ptr<Observer<T>> observer) const
		{
			ThrowIfNull();
			return m_source->Subscribe(std::move(observer));
		}

		Disposable Subscribe() const
		{
			return Subscribe([](const T&) {});
		}

		// onNext: f(const T&) or f()
		template <class OnNext>
			requires(!Detail::IsObserverPtr<std::decay_t<OnNext>>::value)
		Disposable Subscribe(OnNext&& onNext) const
		{
			return Subscribe(Detail::MakeAnonymousObserver<T>(std::forward<OnNext>(onNext), Detail::DefaultOnErrorResume, Detail::DefaultOnCompleted));
		}

		// onCompleted: f(Result) or f()
		template <class OnNext, class OnCompleted>
		Disposable Subscribe(OnNext&& onNext, OnCompleted&& onCompleted) const
		{
			return Subscribe(Detail::MakeAnonymousObserver<T>(std::forward<OnNext>(onNext), Detail::DefaultOnErrorResume, std::forward<OnCompleted>(onCompleted)));
		}

		// onErrorResume: f(std::exception_ptr)
		template <class OnNext, class OnErrorResume, class OnCompleted>
		Disposable Subscribe(OnNext&& onNext, OnErrorResume&& onErrorResume, OnCompleted&& onCompleted) const
		{
			return Subscribe(Detail::MakeAnonymousObserver<T>(std::forward<OnNext>(onNext), std::forward<OnErrorResume>(onErrorResume), std::forward<OnCompleted>(onCompleted)));
		}

		// ---- Operators (R3/Operators/*.hpp) ----

		template <class Predicate>
		Observable<T> Where(Predicate predicate) const;

		template <class Selector>
		Observable<Detail::SelectResultT<T, Selector>> Select(Selector selector) const;

		// C#: Do(onNext = null, onErrorResume = null, onCompleted = null, onDispose = null, onSubscribe = null)
		Observable<T> Do(std::function<void(const T&)> onNext = nullptr, std::function<void(std::exception_ptr)> onErrorResume = nullptr,
			std::function<void(Result)> onCompleted = nullptr, std::function<void()> onDispose = nullptr, std::function<void()> onSubscribe = nullptr) const;

		Observable<T> Take(int count) const;
		Observable<T> Skip(int count) const;

		template <class Predicate>
		Observable<T> TakeWhile(Predicate predicate) const;

		template <class Predicate>
		Observable<T> SkipWhile(Predicate predicate) const;

		template <class U>
		Observable<T> TakeUntil(Observable<U> other) const;

		Observable<T> TakeUntil(CancellationToken cancellationToken) const;

		Observable<T> DistinctUntilChanged() const;

		// Scan(f): the first value passes as is. Scan(seed, f): starts from seed.
		template <class Accumulator>
		Observable<T> Scan(Accumulator accumulator) const;

		template <class TAccumulate, class Accumulator>
		Observable<TAccumulate> Scan(TAccumulate seed, Accumulator accumulator) const;

		// (Previous, Current)
		Observable<PairwiseValue<T>> Pairwise() const;

		Observable<T> Prepend(T value) const;

		Observable<T> AsObservable() const { return *this; }
		Observable<Unit> AsUnitObservable() const;

		Observable<T> Merge(Observable<T> other) const;

		// Time / frame based. The provider defaults to ObservableSystem::Default*Provider.
		Observable<T> ThrottleFirst(TimeSpan timeSpan, std::shared_ptr<TimeProvider> timeProvider = nullptr) const;
		Observable<T> ThrottleFirstFrame(int frameCount, std::shared_ptr<FrameProvider> frameProvider = nullptr) const;
		Observable<T> Debounce(TimeSpan timeSpan, std::shared_ptr<TimeProvider> timeProvider = nullptr) const;
		Observable<T> DebounceFrame(int frameCount, std::shared_ptr<FrameProvider> frameProvider = nullptr) const;
		Observable<T> DelayFrame(int frameCount, std::shared_ptr<FrameProvider> frameProvider = nullptr) const;

		// ---- Async (await the stream) ----

		UniTask<T> FirstAsync(CancellationToken cancellationToken = {}) const;

		template <class Predicate>
			requires std::is_invocable_r_v<bool, Predicate&, const T&>
		UniTask<T> FirstAsync(Predicate predicate, CancellationToken cancellationToken = {}) const;

		UniTask<T> FirstOrDefaultAsync(T defaultValue = T{}, CancellationToken cancellationToken = {}) const;
		UniTask<T> LastAsync(CancellationToken cancellationToken = {}) const;
		UniTask<T> LastOrDefaultAsync(T defaultValue = T{}, CancellationToken cancellationToken = {}) const;

		// Waits for completion (fails if the stream completes with a failure).
		UniTask<void> WaitAsync(CancellationToken cancellationToken = {}) const;

		UniTask<std::vector<T>> ToArrayAsync(CancellationToken cancellationToken = {}) const;

		// ---- ReactiveProperty ----

		ReadOnlyReactiveProperty<T> ToReadOnlyReactiveProperty(T initialValue = T{}) const;

		// ---- Factories (R3/Factories/*.hpp). Call as Observable<>::Xxx ----

		template <class V>
		static Observable<std::decay_t<V>> Return(V&& value);

		template <class V>
		static Observable<V> Empty();

		template <class V>
		static Observable<V> Never();

		template <class V>
		static Observable<V> Throw(std::exception_ptr error);

		static Observable<int> Range(int start, int count);

		// subscribe: Disposable(std::shared_ptr<Observer<V>>)
		template <class V, class SubscribeFunc>
		static Observable<V> Create(SubscribeFunc subscribe);

		// factory: Observable<V>()
		template <class Factory>
		static auto Defer(Factory factory) -> std::invoke_result_t<Factory&>;

		static Observable<Unit> EveryUpdate(CancellationToken cancellationToken = {});
		static Observable<Unit> EveryUpdate(std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken = {});

		static Observable<Unit> TimerFrame(int dueTimeFrame, CancellationToken cancellationToken = {});
		static Observable<Unit> TimerFrame(int dueTimeFrame, int periodFrame, CancellationToken cancellationToken = {});
		static Observable<Unit> TimerFrame(int dueTimeFrame, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken = {});
		static Observable<Unit> TimerFrame(int dueTimeFrame, int periodFrame, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken = {});
		static Observable<Unit> IntervalFrame(int periodFrame, CancellationToken cancellationToken = {});
		static Observable<Unit> IntervalFrame(int periodFrame, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken = {});

		static Observable<Unit> Timer(TimeSpan dueTime, CancellationToken cancellationToken = {});
		static Observable<Unit> Timer(TimeSpan dueTime, TimeSpan period, CancellationToken cancellationToken = {});
		static Observable<Unit> Timer(TimeSpan dueTime, std::shared_ptr<TimeProvider> timeProvider, CancellationToken cancellationToken = {});
		static Observable<Unit> Timer(TimeSpan dueTime, TimeSpan period, std::shared_ptr<TimeProvider> timeProvider, CancellationToken cancellationToken = {});
		static Observable<Unit> Interval(TimeSpan period, CancellationToken cancellationToken = {});
		static Observable<Unit> Interval(TimeSpan period, std::shared_ptr<TimeProvider> timeProvider, CancellationToken cancellationToken = {});

		template <class V>
		static Observable<V> Merge(std::vector<Observable<V>> sources);

		template <class V, class... Rest>
		static Observable<V> Merge(Observable<V> first, Rest... rest);

		friend bool operator==(const Observable& a, const Observable& b) noexcept { return a.m_source == b.m_source; }

	protected:
		void ThrowIfNull() const
		{
			if (!m_source)
			{
				throw InvalidOperationException{ "Observable is null." };
			}
		}

		std::shared_ptr<ObservableBase<T>> m_source;
	};

	namespace Detail
	{
		inline std::shared_ptr<FrameProvider> OrDefault(std::shared_ptr<FrameProvider> provider)
		{
			return provider ? std::move(provider) : ObservableSystem::DefaultFrameProvider();
		}

		inline std::shared_ptr<TimeProvider> OrDefault(std::shared_ptr<TimeProvider> provider)
		{
			return provider ? std::move(provider) : ObservableSystem::DefaultTimeProvider();
		}
	}
}

#include "R3/Factories/Factories.hpp"
#include "R3/Operators/Operators.hpp"
#include "R3/Operators/AsyncOperators.hpp"
#include "R3/ReactiveProperty.hpp"
