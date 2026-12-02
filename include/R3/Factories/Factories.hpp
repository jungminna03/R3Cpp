// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include "R3/Observable.hpp"

namespace R3
{
	namespace Detail
	{
		// Forwards everything to another observer. Used when the same observer must not be subscribed twice (Defer ...).
		template <class T>
		class WrappedObserver final : public ForwardingObserver<T, T>
		{
		public:
			using ForwardingObserver<T, T>::ForwardingObserver;

		protected:
			void OnNextCore(const T& value) override { this->m_observer->OnNext(value); }
		};

		template <class T>
		std::shared_ptr<Observer<T>> Wrap(std::shared_ptr<Observer<T>> observer)
		{
			return Detail::MakeShared<WrappedObserver<T>>(std::move(observer));
		}

		// A frame work item that is also the subscription (R3: CancellableFrameRunnerWorkItemBase).
		template <class T>
		class FrameRunnerWorkItemBase : public IFrameRunnerWorkItem, public IDisposable, public std::enable_shared_from_this<FrameRunnerWorkItemBase<T>>
		{
		public:
			explicit FrameRunnerWorkItemBase(std::shared_ptr<Observer<T>> observer)
				: m_observer{ std::move(observer) } {}

			// Completes the stream when the token is canceled.
			void RegisterCancellation(const CancellationToken& cancellationToken)
			{
				if (!cancellationToken.CanBeCanceled())
				{
					return;
				}
				std::weak_ptr<FrameRunnerWorkItemBase> weakSelf = this->shared_from_this();
				m_registration = cancellationToken.Register([weakSelf] {
					if (auto self = weakSelf.lock())
					{
						self->PublishOnCompleted();
					}
				});
			}

			bool MoveNext(std::int64_t frameCount) final
			{
				if (m_disposed)
				{
					return false;
				}
				return MoveNextCore(frameCount);
			}

			void Dispose() override
			{
				if (m_disposed)
				{
					return;
				}
				m_disposed = true;
				std::exchange(m_registration, {}).Dispose();
				m_observer = nullptr;
			}

		protected:
			virtual bool MoveNextCore(std::int64_t frameCount) = 0;

			void PublishOnNext(const T& value)
			{
				if (auto observer = m_observer)
				{
					observer->OnNext(value);
				}
			}

			bool PublishOnCompleted(Result result = Result::Success)
			{
				if (auto observer = m_observer)
				{
					observer->OnCompleted(std::move(result));
				}
				Dispose();
				return false;
			}

			bool IsDisposed() const noexcept { return m_disposed; }

		private:
			std::shared_ptr<Observer<T>> m_observer;
			CancellationTokenRegistration m_registration;
			bool m_disposed = false;
		};

		// ---- Return / Empty / Never / Throw / Range ----

		template <class T>
		class ReturnObservable final : public ObservableBase<T>
		{
		public:
			explicit ReturnObservable(T value)
				: m_value{ std::move(value) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				observer->OnNext(m_value);
				observer->OnCompleted();
				return Disposable::Empty;
			}

		private:
			T m_value;
		};

		template <class T>
		class EmptyObservable final : public ObservableBase<T>
		{
		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				observer->OnCompleted();
				return Disposable::Empty;
			}
		};

		template <class T>
		class NeverObservable final : public ObservableBase<T>
		{
		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>>) override { return Disposable::Empty; }
		};

		template <class T>
		class ThrowObservable final : public ObservableBase<T>
		{
		public:
			explicit ThrowObservable(std::exception_ptr error)
				: m_error{ std::move(error) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				observer->OnCompleted(Result::Failure(m_error));
				return Disposable::Empty;
			}

		private:
			std::exception_ptr m_error;
		};

		class RangeObservable final : public ObservableBase<int>
		{
		public:
			RangeObservable(int start, int count)
				: m_start{ start }, m_count{ count } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<int>> observer) override
			{
				for (int i = 0; i < m_count; ++i)
				{
					if (observer->IsDisposed())
					{
						return Disposable::Empty;
					}
					observer->OnNext(m_start + i);
				}
				observer->OnCompleted();
				return Disposable::Empty;
			}

		private:
			int m_start;
			int m_count;
		};

		// ---- Create / Defer ----

		template <class T, class SubscribeFunc>
		class AnonymousObservable final : public ObservableBase<T>
		{
		public:
			explicit AnonymousObservable(SubscribeFunc subscribe)
				: m_subscribe{ std::move(subscribe) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				return m_subscribe(std::move(observer));
			}

		private:
			SubscribeFunc m_subscribe;
		};

		template <class T, class Factory>
		class DeferObservable final : public ObservableBase<T>
		{
		public:
			explicit DeferObservable(Factory factory)
				: m_factory{ std::move(factory) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				Observable<T> source;
				try
				{
					source = m_factory();
				}
				catch (...)
				{
					observer->OnCompleted(Result::Failure(std::current_exception()));
					return Disposable::Empty;
				}
				return source.Subscribe(Wrap(std::move(observer)));
			}

		private:
			Factory m_factory;
		};

		// ---- Frame based ----

		class EveryUpdateObservable final : public ObservableBase<Unit>
		{
		public:
			EveryUpdateObservable(std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken)
				: m_frameProvider{ std::move(frameProvider) }, m_cancellationToken{ std::move(cancellationToken) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<Unit>> observer) override
			{
				auto runner = Detail::MakeShared<Runner>(std::move(observer));
				runner->RegisterCancellation(m_cancellationToken);
				m_frameProvider->Register(runner);
				return Disposable{ runner };
			}

		private:
			class Runner final : public FrameRunnerWorkItemBase<Unit>
			{
			public:
				using FrameRunnerWorkItemBase<Unit>::FrameRunnerWorkItemBase;

			protected:
				bool MoveNextCore(std::int64_t) override
				{
					PublishOnNext(Unit::Default);
					return true;
				}
			};

			std::shared_ptr<FrameProvider> m_frameProvider;
			CancellationToken m_cancellationToken;
		};

		// Emits after `dueTimeFrame` frames; then every `periodFrame` frames (periodFrame <= 0 = once, then completes).
		class TimerFrameObservable final : public ObservableBase<Unit>
		{
		public:
			TimerFrameObservable(int dueTimeFrame, int periodFrame, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken)
				: m_dueTimeFrame{ dueTimeFrame < 1 ? 1 : dueTimeFrame }, m_periodFrame{ periodFrame }, m_frameProvider{ std::move(frameProvider) }
				, m_cancellationToken{ std::move(cancellationToken) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<Unit>> observer) override
			{
				auto runner = Detail::MakeShared<Runner>(std::move(observer), m_dueTimeFrame, m_periodFrame);
				runner->RegisterCancellation(m_cancellationToken);
				m_frameProvider->Register(runner);
				return Disposable{ runner };
			}

		private:
			class Runner final : public FrameRunnerWorkItemBase<Unit>
			{
			public:
				Runner(std::shared_ptr<Observer<Unit>> observer, int dueTimeFrame, int periodFrame)
					: FrameRunnerWorkItemBase<Unit>{ std::move(observer) }, m_remaining{ dueTimeFrame }, m_periodFrame{ periodFrame } {}

			protected:
				bool MoveNextCore(std::int64_t) override
				{
					if (--m_remaining > 0)
					{
						return true;
					}
					PublishOnNext(Unit::Default);
					if (m_periodFrame <= 0)
					{
						return PublishOnCompleted();
					}
					m_remaining = m_periodFrame;
					return !IsDisposed();
				}

			private:
				int m_remaining;
				int m_periodFrame;
			};

			int m_dueTimeFrame;
			int m_periodFrame;
			std::shared_ptr<FrameProvider> m_frameProvider;
			CancellationToken m_cancellationToken;
		};

		// ---- Time based ----

		// Emits after dueTime; then every period (InfiniteTimeSpan = once, then completes).
		class TimerObservable final : public ObservableBase<Unit>
		{
		public:
			TimerObservable(TimeSpan dueTime, TimeSpan period, std::shared_ptr<TimeProvider> timeProvider, CancellationToken cancellationToken)
				: m_dueTime{ dueTime }, m_period{ period }, m_timeProvider{ std::move(timeProvider) }, m_cancellationToken{ std::move(cancellationToken) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<Unit>> observer) override
			{
				auto subscription = Detail::MakeShared<TimerSubscription>(std::move(observer), m_period.count() > 0);
				std::weak_ptr<TimerSubscription> weak = subscription;
				const TimeSpan dueTime = m_dueTime.count() < 0 ? TimeSpan::zero() : m_dueTime;
				subscription->timer = m_timeProvider->CreateTimer([weak] {
					if (auto s = weak.lock())
					{
						s->Fire();
					}
				}, dueTime, m_period.count() > 0 ? m_period : InfiniteTimeSpan);
				if (m_cancellationToken.CanBeCanceled())
				{
					subscription->registration = m_cancellationToken.Register([weak] {
						if (auto s = weak.lock())
						{
							s->Complete();
						}
					});
				}
				return Disposable{ subscription };
			}

		private:
			struct TimerSubscription final : IDisposable
			{
				TimerSubscription(std::shared_ptr<Observer<Unit>> observer, bool periodic)
					: observer{ std::move(observer) }, periodic{ periodic } {}

				void Fire()
				{
					auto o = observer;
					if (!o)
					{
						return;
					}
					o->OnNext(Unit::Default);
					if (!periodic)
					{
						o->OnCompleted();
						Dispose();
					}
				}

				void Complete()
				{
					if (auto o = observer)
					{
						o->OnCompleted();
					}
					Dispose();
				}

				void Dispose() override
				{
					if (timer)
					{
						std::exchange(timer, nullptr)->Dispose();
					}
					std::exchange(registration, {}).Dispose();
					observer = nullptr;
				}

				std::shared_ptr<Observer<Unit>> observer;
				std::shared_ptr<ITimer> timer;
				CancellationTokenRegistration registration;
				bool periodic;
			};

			TimeSpan m_dueTime;
			TimeSpan m_period;
			std::shared_ptr<TimeProvider> m_timeProvider;
			CancellationToken m_cancellationToken;
		};

		// ---- Merge ----

		template <class T>
		class MergeObservable final : public ObservableBase<T>
		{
		public:
			explicit MergeObservable(std::vector<Observable<T>> sources)
				: m_sources{ std::move(sources) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				auto state = Detail::MakeShared<State>();
				state->observer = std::move(observer);
				state->remaining = static_cast<int>(m_sources.size());
				state->alive = state->remaining;
				if (state->remaining == 0)
				{
					state->observer->OnCompleted();
					return Disposable::Empty;
				}
				auto disposables = state->disposables;
				for (const Observable<T>& source : m_sources)
				{
					disposables->Add(source.Subscribe(Detail::MakeShared<Inner>(state)));
				}
				return Disposable{ disposables };
			}

		private:
			struct State
			{
				std::shared_ptr<Observer<T>> observer;
				std::shared_ptr<CompositeDisposable> disposables = Detail::MakeShared<CompositeDisposable>();
				int remaining = 0; // sources that have not completed
				int alive = 0;     // sources that have neither completed nor been released
			};

			class Inner final : public Observer<T>
			{
			public:
				explicit Inner(std::shared_ptr<State> state)
					: m_state{ std::move(state) } {}

				// One source vanished: the downstream is released only when no source is left.
				void OnSourceReleased() override
				{
					auto state = m_state;
					this->Dispose();
					if (--state->alive == 0 && state->observer)
					{
						state->observer->OnSourceReleased();
					}
				}

			protected:
				void OnNextCore(const T& value) override { m_state->observer->OnNext(value); }
				void OnErrorResumeCore(std::exception_ptr error) override { m_state->observer->OnErrorResume(std::move(error)); }

				void OnCompletedCore(Result result) override
				{
					if (result.IsFailure())
					{
						m_state->observer->OnCompleted(std::move(result));
						return;
					}
					--m_state->alive;
					if (--m_state->remaining == 0)
					{
						m_state->observer->OnCompleted();
					}
				}

			private:
				std::shared_ptr<State> m_state;
			};

			std::vector<Observable<T>> m_sources;
		};
	}

	// ---- Observable<T> static factories ----

	template <class T>
	template <class V>
	Observable<std::decay_t<V>> Observable<T>::Return(V&& value)
	{
		return Observable<std::decay_t<V>>{ Detail::MakeShared<Detail::ReturnObservable<std::decay_t<V>>>(std::forward<V>(value)) };
	}

	template <class T>
	template <class V>
	Observable<V> Observable<T>::Empty()
	{
		return Observable<V>{ Detail::MakeShared<Detail::EmptyObservable<V>>() };
	}

	template <class T>
	template <class V>
	Observable<V> Observable<T>::Never()
	{
		return Observable<V>{ Detail::MakeShared<Detail::NeverObservable<V>>() };
	}

	template <class T>
	template <class V>
	Observable<V> Observable<T>::Throw(std::exception_ptr error)
	{
		return Observable<V>{ Detail::MakeShared<Detail::ThrowObservable<V>>(std::move(error)) };
	}

	template <class T>
	Observable<int> Observable<T>::Range(int start, int count)
	{
		return Observable<int>{ Detail::MakeShared<Detail::RangeObservable>(start, count) };
	}

	template <class T>
	template <class V, class SubscribeFunc>
	Observable<V> Observable<T>::Create(SubscribeFunc subscribe)
	{
		return Observable<V>{ Detail::MakeShared<Detail::AnonymousObservable<V, SubscribeFunc>>(std::move(subscribe)) };
	}

	template <class T>
	template <class Factory>
	auto Observable<T>::Defer(Factory factory) -> std::invoke_result_t<Factory&>
	{
		using Result = std::invoke_result_t<Factory&>;
		using V = typename Result::ValueType;
		return Result{ Detail::MakeShared<Detail::DeferObservable<V, Factory>>(std::move(factory)) };
	}

	template <class T>
	Observable<Unit> Observable<T>::EveryUpdate(CancellationToken cancellationToken)
	{
		return EveryUpdate(ObservableSystem::DefaultFrameProvider(), std::move(cancellationToken));
	}

	template <class T>
	Observable<Unit> Observable<T>::EveryUpdate(std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken)
	{
		if (cancellationToken.IsCancellationRequested())
		{
			return Empty<Unit>();
		}
		return Observable<Unit>{ Detail::MakeShared<Detail::EveryUpdateObservable>(Detail::OrDefault(std::move(frameProvider)), std::move(cancellationToken)) };
	}

	template <class T>
	Observable<Unit> Observable<T>::TimerFrame(int dueTimeFrame, CancellationToken cancellationToken)
	{
		return TimerFrame(dueTimeFrame, 0, nullptr, std::move(cancellationToken));
	}

	template <class T>
	Observable<Unit> Observable<T>::TimerFrame(int dueTimeFrame, int periodFrame, CancellationToken cancellationToken)
	{
		return TimerFrame(dueTimeFrame, periodFrame, nullptr, std::move(cancellationToken));
	}

	template <class T>
	Observable<Unit> Observable<T>::TimerFrame(int dueTimeFrame, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken)
	{
		return TimerFrame(dueTimeFrame, 0, std::move(frameProvider), std::move(cancellationToken));
	}

	template <class T>
	Observable<Unit> Observable<T>::TimerFrame(int dueTimeFrame, int periodFrame, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken)
	{
		if (cancellationToken.IsCancellationRequested())
		{
			return Empty<Unit>();
		}
		return Observable<Unit>{ Detail::MakeShared<Detail::TimerFrameObservable>(dueTimeFrame, periodFrame, Detail::OrDefault(std::move(frameProvider)), std::move(cancellationToken)) };
	}

	template <class T>
	Observable<Unit> Observable<T>::IntervalFrame(int periodFrame, CancellationToken cancellationToken)
	{
		return IntervalFrame(periodFrame, nullptr, std::move(cancellationToken));
	}

	template <class T>
	Observable<Unit> Observable<T>::IntervalFrame(int periodFrame, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken)
	{
		const int period = periodFrame < 1 ? 1 : periodFrame;
		return TimerFrame(period, period, std::move(frameProvider), std::move(cancellationToken));
	}

	template <class T>
	Observable<Unit> Observable<T>::Timer(TimeSpan dueTime, CancellationToken cancellationToken)
	{
		return Timer(dueTime, InfiniteTimeSpan, nullptr, std::move(cancellationToken));
	}

	template <class T>
	Observable<Unit> Observable<T>::Timer(TimeSpan dueTime, TimeSpan period, CancellationToken cancellationToken)
	{
		return Timer(dueTime, period, nullptr, std::move(cancellationToken));
	}

	template <class T>
	Observable<Unit> Observable<T>::Timer(TimeSpan dueTime, std::shared_ptr<TimeProvider> timeProvider, CancellationToken cancellationToken)
	{
		return Timer(dueTime, InfiniteTimeSpan, std::move(timeProvider), std::move(cancellationToken));
	}

	template <class T>
	Observable<Unit> Observable<T>::Timer(TimeSpan dueTime, TimeSpan period, std::shared_ptr<TimeProvider> timeProvider, CancellationToken cancellationToken)
	{
		if (cancellationToken.IsCancellationRequested())
		{
			return Empty<Unit>();
		}
		return Observable<Unit>{ Detail::MakeShared<Detail::TimerObservable>(dueTime, period, Detail::OrDefault(std::move(timeProvider)), std::move(cancellationToken)) };
	}

	template <class T>
	Observable<Unit> Observable<T>::Interval(TimeSpan period, CancellationToken cancellationToken)
	{
		return Timer(period, period, nullptr, std::move(cancellationToken));
	}

	template <class T>
	Observable<Unit> Observable<T>::Interval(TimeSpan period, std::shared_ptr<TimeProvider> timeProvider, CancellationToken cancellationToken)
	{
		return Timer(period, period, std::move(timeProvider), std::move(cancellationToken));
	}

	template <class T>
	template <class V>
	Observable<V> Observable<T>::Merge(std::vector<Observable<V>> sources)
	{
		return Observable<V>{ Detail::MakeShared<Detail::MergeObservable<V>>(std::move(sources)) };
	}

	template <class T>
	template <class V, class... Rest>
	Observable<V> Observable<T>::Merge(Observable<V> first, Rest... rest)
	{
		return Merge(std::vector<Observable<V>>{ std::move(first), Observable<V>{ std::move(rest) }... });
	}
}
