// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <deque>
#include <optional>
#include "R3/Observable.hpp"

namespace R3
{
	namespace Detail
	{
		// source.Subscribe(makeObserver(downstream)) — the shape of most operators.
		template <class TOut, class TIn, class MakeObserver>
		class OperatorObservable final : public ObservableBase<TOut>
		{
		public:
			OperatorObservable(Observable<TIn> source, MakeObserver makeObserver)
				: m_source{ std::move(source) }, m_makeObserver{ std::move(makeObserver) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<TOut>> observer) override
			{
				return m_source.Subscribe(m_makeObserver(std::move(observer)));
			}

		private:
			Observable<TIn> m_source;
			MakeObserver m_makeObserver;
		};

		template <class TOut, class TIn, class MakeObserver>
		Observable<TOut> MakeOperator(const Observable<TIn>& source, MakeObserver makeObserver)
		{
			if (!source)
			{
				throw InvalidOperationException{ "Observable is null." };
			}
			return Observable<TOut>{ Detail::MakeShared<OperatorObservable<TOut, TIn, MakeObserver>>(source, std::move(makeObserver)) };
		}

		// ---- Where / Select / Do ----

		template <class T, class Predicate>
		class WhereObserver final : public ForwardingObserver<T, T>
		{
		public:
			WhereObserver(std::shared_ptr<Observer<T>> observer, Predicate predicate)
				: ForwardingObserver<T, T>{ std::move(observer) }, m_predicate{ std::move(predicate) } {}

		protected:
			void OnNextCore(const T& value) override
			{
				if (m_predicate(value))
				{
					this->m_observer->OnNext(value);
				}
			}

		private:
			Predicate m_predicate;
		};

		template <class T, class TResult, class Selector>
		class SelectObserver final : public ForwardingObserver<T, TResult>
		{
		public:
			SelectObserver(std::shared_ptr<Observer<TResult>> observer, Selector selector)
				: ForwardingObserver<T, TResult>{ std::move(observer) }, m_selector{ std::move(selector) } {}

		protected:
			void OnNextCore(const T& value) override { this->m_observer->OnNext(m_selector(value)); }

		private:
			Selector m_selector;
		};

		template <class T>
		struct DoActions
		{
			std::function<void(const T&)> onNext;
			std::function<void(std::exception_ptr)> onErrorResume;
			std::function<void(Result)> onCompleted;
			std::function<void()> onDispose;
			std::function<void()> onSubscribe;
		};

		template <class T>
		class DoObserver final : public ForwardingObserver<T, T>
		{
		public:
			DoObserver(std::shared_ptr<Observer<T>> observer, std::shared_ptr<const DoActions<T>> actions)
				: ForwardingObserver<T, T>{ std::move(observer) }, m_actions{ std::move(actions) } {}

		protected:
			void OnNextCore(const T& value) override
			{
				if (m_actions->onNext)
				{
					m_actions->onNext(value);
				}
				this->m_observer->OnNext(value);
			}

			void OnErrorResumeCore(std::exception_ptr error) override
			{
				if (m_actions->onErrorResume)
				{
					m_actions->onErrorResume(error);
				}
				this->m_observer->OnErrorResume(std::move(error));
			}

			void OnCompletedCore(Result result) override
			{
				if (m_actions->onCompleted)
				{
					m_actions->onCompleted(result);
				}
				this->m_observer->OnCompleted(std::move(result));
			}

			void DisposeCore() override
			{
				if (m_actions->onDispose)
				{
					m_actions->onDispose();
				}
			}

		private:
			std::shared_ptr<const DoActions<T>> m_actions;
		};

		template <class T>
		class DoObservable final : public ObservableBase<T>
		{
		public:
			DoObservable(Observable<T> source, std::shared_ptr<const DoActions<T>> actions)
				: m_source{ std::move(source) }, m_actions{ std::move(actions) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				if (m_actions->onSubscribe)
				{
					m_actions->onSubscribe();
				}
				return m_source.Subscribe(Detail::MakeShared<DoObserver<T>>(std::move(observer), m_actions));
			}

		private:
			Observable<T> m_source;
			std::shared_ptr<const DoActions<T>> m_actions;
		};

		// ---- Take / Skip / TakeWhile / SkipWhile ----

		template <class T>
		class TakeObserver final : public ForwardingObserver<T, T>
		{
		public:
			TakeObserver(std::shared_ptr<Observer<T>> observer, int count)
				: ForwardingObserver<T, T>{ std::move(observer) }, m_remaining{ count } {}

		protected:
			void OnNextCore(const T& value) override
			{
				if (m_remaining > 0)
				{
					--m_remaining;
					this->m_observer->OnNext(value);
				}
				if (m_remaining == 0)
				{
					this->m_observer->OnCompleted();
				}
			}

		private:
			int m_remaining;
		};

		template <class T>
		class SkipObserver final : public ForwardingObserver<T, T>
		{
		public:
			SkipObserver(std::shared_ptr<Observer<T>> observer, int count)
				: ForwardingObserver<T, T>{ std::move(observer) }, m_remaining{ count } {}

		protected:
			void OnNextCore(const T& value) override
			{
				if (m_remaining > 0)
				{
					--m_remaining;
					return;
				}
				this->m_observer->OnNext(value);
			}

		private:
			int m_remaining;
		};

		template <class T, class Predicate>
		class TakeWhileObserver final : public ForwardingObserver<T, T>
		{
		public:
			TakeWhileObserver(std::shared_ptr<Observer<T>> observer, Predicate predicate)
				: ForwardingObserver<T, T>{ std::move(observer) }, m_predicate{ std::move(predicate) } {}

		protected:
			void OnNextCore(const T& value) override
			{
				if (m_predicate(value))
				{
					this->m_observer->OnNext(value);
				}
				else
				{
					this->m_observer->OnCompleted();
				}
			}

		private:
			Predicate m_predicate;
		};

		template <class T, class Predicate>
		class SkipWhileObserver final : public ForwardingObserver<T, T>
		{
		public:
			SkipWhileObserver(std::shared_ptr<Observer<T>> observer, Predicate predicate)
				: ForwardingObserver<T, T>{ std::move(observer) }, m_predicate{ std::move(predicate) } {}

		protected:
			void OnNextCore(const T& value) override
			{
				if (m_skipping && m_predicate(value))
				{
					return;
				}
				m_skipping = false;
				this->m_observer->OnNext(value);
			}

		private:
			Predicate m_predicate;
			bool m_skipping = true;
		};

		// ---- TakeUntil ----

		template <class T, class TOther>
		class TakeUntilObservable final : public ObservableBase<T>
		{
		public:
			TakeUntilObservable(Observable<T> source, Observable<TOther> other)
				: m_source{ std::move(source) }, m_other{ std::move(other) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				auto takeUntil = Detail::MakeShared<Main>(std::move(observer));
				auto stopper = Detail::MakeShared<Stopper>(takeUntil);
				takeUntil->m_stopper = stopper;
				Disposable stopperSubscription = m_other.Subscribe(stopper);
				try
				{
					return m_source.Subscribe(takeUntil); // the subscription contains self and the stopper
				}
				catch (...)
				{
					stopperSubscription.Dispose();
					throw;
				}
			}

		private:
			class Stopper;

			class Main final : public ForwardingObserver<T, T>
			{
			public:
				using ForwardingObserver<T, T>::ForwardingObserver;

				std::shared_ptr<Stopper> m_stopper;

			protected:
				void OnNextCore(const T& value) override { this->m_observer->OnNext(value); }

				void DisposeCore() override
				{
					if (auto stopper = std::exchange(m_stopper, nullptr))
					{
						stopper->Dispose();
					}
				}
			};

			class Stopper final : public Observer<TOther>
			{
			public:
				explicit Stopper(std::weak_ptr<Main> parent)
					: m_parent{ std::move(parent) } {}

			protected:
				void OnNextCore(const TOther&) override
				{
					if (auto parent = m_parent.lock())
					{
						parent->OnCompleted();
					}
					this->Dispose();
				}

				void OnErrorResumeCore(std::exception_ptr error) override
				{
					if (auto parent = m_parent.lock())
					{
						parent->OnErrorResume(std::move(error));
					}
				}

				void OnCompletedCore(Result result) override
				{
					if (auto parent = m_parent.lock())
					{
						parent->OnCompleted(std::move(result));
					}
				}

			private:
				std::weak_ptr<Main> m_parent;
			};

			Observable<T> m_source;
			Observable<TOther> m_other;
		};

		template <class T>
		class TakeUntilCancellationObserver final : public ForwardingObserver<T, T>
		{
		public:
			using ForwardingObserver<T, T>::ForwardingObserver;

			void RegisterCancellation(const CancellationToken& cancellationToken)
			{
				std::weak_ptr<Observer<T>> weakSelf = this->shared_from_this();
				m_registration = cancellationToken.Register([weakSelf] {
					if (auto self = weakSelf.lock())
					{
						self->OnCompleted();
					}
				});
			}

		protected:
			void OnNextCore(const T& value) override { this->m_observer->OnNext(value); }
			void DisposeCore() override { std::exchange(m_registration, {}).Dispose(); }

		private:
			CancellationTokenRegistration m_registration;
		};

		// ---- DistinctUntilChanged / Scan / Pairwise / Prepend ----

		template <class T>
		class DistinctUntilChangedObserver final : public ForwardingObserver<T, T>
		{
		public:
			using ForwardingObserver<T, T>::ForwardingObserver;

		protected:
			void OnNextCore(const T& value) override
			{
				if (m_last && *m_last == value)
				{
					return;
				}
				m_last = value;
				this->m_observer->OnNext(value);
			}

		private:
			std::optional<T> m_last;
		};

		template <class T, class Accumulator>
		class ScanObserver final : public ForwardingObserver<T, T>
		{
		public:
			ScanObserver(std::shared_ptr<Observer<T>> observer, Accumulator accumulator)
				: ForwardingObserver<T, T>{ std::move(observer) }, m_accumulator{ std::move(accumulator) } {}

		protected:
			void OnNextCore(const T& value) override
			{
				if (!m_accumulation)
				{
					m_accumulation = value;
				}
				else
				{
					m_accumulation = m_accumulator(*m_accumulation, value);
				}
				this->m_observer->OnNext(*m_accumulation);
			}

		private:
			Accumulator m_accumulator;
			std::optional<T> m_accumulation;
		};

		template <class T, class TAccumulate, class Accumulator>
		class ScanSeedObserver final : public ForwardingObserver<T, TAccumulate>
		{
		public:
			ScanSeedObserver(std::shared_ptr<Observer<TAccumulate>> observer, TAccumulate seed, Accumulator accumulator)
				: ForwardingObserver<T, TAccumulate>{ std::move(observer) }, m_accumulation{ std::move(seed) }, m_accumulator{ std::move(accumulator) } {}

		protected:
			void OnNextCore(const T& value) override
			{
				m_accumulation = m_accumulator(m_accumulation, value);
				this->m_observer->OnNext(m_accumulation);
			}

		private:
			TAccumulate m_accumulation;
			Accumulator m_accumulator;
		};

		template <class T>
		class PairwiseObserver final : public ForwardingObserver<T, PairwiseValue<T>>
		{
		public:
			using ForwardingObserver<T, PairwiseValue<T>>::ForwardingObserver;

		protected:
			void OnNextCore(const T& value) override
			{
				if (m_previous)
				{
					this->m_observer->OnNext(PairwiseValue<T>{ *m_previous, value });
				}
				m_previous = value;
			}

		private:
			std::optional<T> m_previous;
		};

		template <class T>
		class PrependObservable final : public ObservableBase<T>
		{
		public:
			PrependObservable(Observable<T> source, T value)
				: m_source{ std::move(source) }, m_value{ std::move(value) } {}

		protected:
			Disposable SubscribeCore(std::shared_ptr<Observer<T>> observer) override
			{
				observer->OnNext(m_value);
				return m_source.Subscribe(Wrap(std::move(observer)));
			}

		private:
			Observable<T> m_source;
			T m_value;
		};

		// ---- Time / frame based ----

		template <class T>
		class ThrottleFirstObserver final : public ForwardingObserver<T, T>
		{
		public:
			ThrottleFirstObserver(std::shared_ptr<Observer<T>> observer, TimeSpan timeSpan, std::shared_ptr<TimeProvider> timeProvider)
				: ForwardingObserver<T, T>{ std::move(observer) }, m_timeSpan{ timeSpan }, m_timeProvider{ std::move(timeProvider) } {}

		protected:
			void OnNextCore(const T& value) override
			{
				const std::int64_t now = m_timeProvider->GetTimestamp();
				if (m_lastEmitted && m_timeProvider->GetElapsedTime(*m_lastEmitted, now) < m_timeSpan)
				{
					return;
				}
				m_lastEmitted = now;
				this->m_observer->OnNext(value);
			}

		private:
			TimeSpan m_timeSpan;
			std::shared_ptr<TimeProvider> m_timeProvider;
			std::optional<std::int64_t> m_lastEmitted;
		};

		template <class T>
		class ThrottleFirstFrameObserver final : public ForwardingObserver<T, T>
		{
		public:
			ThrottleFirstFrameObserver(std::shared_ptr<Observer<T>> observer, int frameCount, std::shared_ptr<FrameProvider> frameProvider)
				: ForwardingObserver<T, T>{ std::move(observer) }, m_frameCount{ frameCount }, m_frameProvider{ std::move(frameProvider) } {}

		protected:
			void OnNextCore(const T& value) override
			{
				const std::int64_t now = m_frameProvider->GetFrameCount();
				if (m_lastEmitted && now - *m_lastEmitted < m_frameCount)
				{
					return;
				}
				m_lastEmitted = now;
				this->m_observer->OnNext(value);
			}

		private:
			int m_frameCount;
			std::shared_ptr<FrameProvider> m_frameProvider;
			std::optional<std::int64_t> m_lastEmitted;
		};

		// Emits the latest value once nothing new arrived for timeSpan. On completion the pending value is emitted first.
		template <class T>
		class DebounceObserver final : public ForwardingObserver<T, T>
		{
		public:
			DebounceObserver(std::shared_ptr<Observer<T>> observer, TimeSpan timeSpan, std::shared_ptr<TimeProvider> timeProvider)
				: ForwardingObserver<T, T>{ std::move(observer) }, m_timeSpan{ timeSpan }, m_timeProvider{ std::move(timeProvider) } {}

		protected:
			void OnNextCore(const T& value) override
			{
				m_latest = value;
				if (!m_timer)
				{
					std::weak_ptr<Observer<T>> weakSelf = this->shared_from_this();
					m_timer = m_timeProvider->CreateTimer([weakSelf] {
						if (auto self = weakSelf.lock())
						{
							static_cast<DebounceObserver&>(*self).Publish();
						}
					}, m_timeSpan, InfiniteTimeSpan);
				}
				else
				{
					m_timer->Change(m_timeSpan, InfiniteTimeSpan);
				}
			}

			void OnCompletedCore(Result result) override
			{
				if (result.IsSuccess())
				{
					Publish();
				}
				this->m_observer->OnCompleted(std::move(result));
			}

			void DisposeCore() override
			{
				if (m_timer)
				{
					std::exchange(m_timer, nullptr)->Dispose();
				}
			}

		private:
			void Publish()
			{
				if (auto latest = std::exchange(m_latest, std::nullopt))
				{
					this->m_observer->OnNext(*latest);
				}
			}

			TimeSpan m_timeSpan;
			std::shared_ptr<TimeProvider> m_timeProvider;
			std::shared_ptr<ITimer> m_timer;
			std::optional<T> m_latest;
		};

		// Shared by DebounceFrame / DelayFrame: an observer that also ticks on the frame provider.
		template <class T>
		class FrameTickingObserver : public ForwardingObserver<T, T>
		{
		public:
			FrameTickingObserver(std::shared_ptr<Observer<T>> observer, std::shared_ptr<FrameProvider> frameProvider)
				: ForwardingObserver<T, T>{ std::move(observer) }, m_frameProvider{ std::move(frameProvider) } {}

		protected:
			// Called once per frame while it returns true (and the observer is alive).
			virtual bool Tick(std::int64_t frameCount) = 0;

			void EnsureTicking()
			{
				if (m_ticking)
				{
					return;
				}
				m_ticking = true;
				std::weak_ptr<Observer<T>> weakSelf = this->shared_from_this();
				m_frameProvider->Register(Detail::MakeShared<TickItem>(weakSelf));
			}

			std::shared_ptr<FrameProvider> m_frameProvider;

		private:
			class TickItem final : public IFrameRunnerWorkItem
			{
			public:
				explicit TickItem(std::weak_ptr<Observer<T>> owner)
					: m_owner{ std::move(owner) } {}

				bool MoveNext(std::int64_t frameCount) override
				{
					auto owner = m_owner.lock();
					if (!owner || owner->IsDisposed())
					{
						return false;
					}
					auto& self = static_cast<FrameTickingObserver&>(*owner);
					const bool keep = self.Tick(frameCount);
					if (!keep)
					{
						self.m_ticking = false;
					}
					return keep;
				}

			private:
				std::weak_ptr<Observer<T>> m_owner;
			};

			bool m_ticking = false;
		};

		template <class T>
		class DebounceFrameObserver final : public FrameTickingObserver<T>
		{
		public:
			DebounceFrameObserver(std::shared_ptr<Observer<T>> observer, int frameCount, std::shared_ptr<FrameProvider> frameProvider)
				: FrameTickingObserver<T>{ std::move(observer), std::move(frameProvider) }, m_frameCount{ frameCount < 1 ? 1 : frameCount } {}

		protected:
			void OnNextCore(const T& value) override
			{
				m_latest = value;
				m_remaining = m_frameCount;
				this->EnsureTicking();
			}

			void OnCompletedCore(Result result) override
			{
				if (result.IsSuccess())
				{
					Publish();
				}
				this->m_observer->OnCompleted(std::move(result));
			}

			bool Tick(std::int64_t) override
			{
				if (!m_latest)
				{
					return false;
				}
				if (--m_remaining > 0)
				{
					return true;
				}
				Publish();
				return false;
			}

		private:
			void Publish()
			{
				if (auto latest = std::exchange(m_latest, std::nullopt))
				{
					this->m_observer->OnNext(*latest);
				}
			}

			int m_frameCount;
			int m_remaining = 0;
			std::optional<T> m_latest;
		};

		// Each value (and the completion) is delivered `frameCount` frames later.
		template <class T>
		class DelayFrameObserver final : public FrameTickingObserver<T>
		{
		public:
			DelayFrameObserver(std::shared_ptr<Observer<T>> observer, int frameCount, std::shared_ptr<FrameProvider> frameProvider)
				: FrameTickingObserver<T>{ std::move(observer), std::move(frameProvider) }, m_frameCount{ frameCount < 1 ? 1 : frameCount } {}

		protected:
			void OnNextCore(const T& value) override
			{
				m_queue.push_back({ m_frameCount, value, std::nullopt });
				this->EnsureTicking();
			}

			void OnCompletedCore(Result result) override
			{
				if (result.IsFailure())
				{
					this->m_observer->OnCompleted(std::move(result));
					return;
				}
				m_queue.push_back({ m_frameCount, std::nullopt, std::move(result) });
				this->EnsureTicking();
			}

			// Keep the observer alive until the delayed completion is delivered.
			bool AutoDisposeOnCompleted() const override { return false; }

			bool Tick(std::int64_t) override
			{
				for (Entry& entry : m_queue)
				{
					--entry.remaining;
				}
				while (!m_queue.empty() && m_queue.front().remaining <= 0)
				{
					Entry entry = std::move(m_queue.front());
					m_queue.pop_front();
					if (entry.value)
					{
						this->m_observer->OnNext(*entry.value);
					}
					else if (entry.completion)
					{
						this->m_observer->OnCompleted(std::move(*entry.completion));
						this->Dispose();
						return false;
					}
				}
				return !m_queue.empty();
			}

		private:
			struct Entry
			{
				int remaining;
				std::optional<T> value;
				std::optional<Result> completion;
			};

			int m_frameCount;
			std::deque<Entry> m_queue;
		};
	}

	// ---- Observable<T> operators ----

	template <class T>
	template <class Predicate>
	Observable<T> Observable<T>::Where(Predicate predicate) const
	{
		return Detail::MakeOperator<T>(*this, [predicate = std::move(predicate)](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::WhereObserver<T, Predicate>>(std::move(observer), predicate);
		});
	}

	template <class T>
	template <class Selector>
	Observable<Detail::SelectResultT<T, Selector>> Observable<T>::Select(Selector selector) const
	{
		using TResult = Detail::SelectResultT<T, Selector>;
		return Detail::MakeOperator<TResult>(*this, [selector = std::move(selector)](std::shared_ptr<Observer<TResult>> observer) {
			return Detail::MakeShared<Detail::SelectObserver<T, TResult, Selector>>(std::move(observer), selector);
		});
	}

	template <class T>
	Observable<T> Observable<T>::Do(std::function<void(const T&)> onNext, std::function<void(std::exception_ptr)> onErrorResume,
		std::function<void(Result)> onCompleted, std::function<void()> onDispose, std::function<void()> onSubscribe) const
	{
		ThrowIfNull();
		auto actions = Detail::MakeShared<Detail::DoActions<T>>(Detail::DoActions<T>{
			std::move(onNext), std::move(onErrorResume), std::move(onCompleted), std::move(onDispose), std::move(onSubscribe) });
		return Observable<T>{ Detail::MakeShared<Detail::DoObservable<T>>(*this, std::move(actions)) };
	}

	template <class T>
	Observable<T> Observable<T>::Take(int count) const
	{
		if (count <= 0)
		{
			return Empty<T>();
		}
		return Detail::MakeOperator<T>(*this, [count](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::TakeObserver<T>>(std::move(observer), count);
		});
	}

	template <class T>
	Observable<T> Observable<T>::Skip(int count) const
	{
		if (count <= 0)
		{
			return *this;
		}
		return Detail::MakeOperator<T>(*this, [count](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::SkipObserver<T>>(std::move(observer), count);
		});
	}

	template <class T>
	template <class Predicate>
	Observable<T> Observable<T>::TakeWhile(Predicate predicate) const
	{
		return Detail::MakeOperator<T>(*this, [predicate = std::move(predicate)](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::TakeWhileObserver<T, Predicate>>(std::move(observer), predicate);
		});
	}

	template <class T>
	template <class Predicate>
	Observable<T> Observable<T>::SkipWhile(Predicate predicate) const
	{
		return Detail::MakeOperator<T>(*this, [predicate = std::move(predicate)](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::SkipWhileObserver<T, Predicate>>(std::move(observer), predicate);
		});
	}

	template <class T>
	template <class U>
	Observable<T> Observable<T>::TakeUntil(Observable<U> other) const
	{
		ThrowIfNull();
		return Observable<T>{ Detail::MakeShared<Detail::TakeUntilObservable<T, U>>(*this, std::move(other)) };
	}

	template <class T>
	Observable<T> Observable<T>::TakeUntil(CancellationToken cancellationToken) const
	{
		if (!cancellationToken.CanBeCanceled())
		{
			return *this;
		}
		if (cancellationToken.IsCancellationRequested())
		{
			return Empty<T>();
		}
		return Detail::MakeOperator<T>(*this, [cancellationToken](std::shared_ptr<Observer<T>> observer) {
			auto takeUntil = Detail::MakeShared<Detail::TakeUntilCancellationObserver<T>>(std::move(observer));
			takeUntil->RegisterCancellation(cancellationToken);
			return takeUntil;
		});
	}

	template <class T>
	Observable<T> Observable<T>::DistinctUntilChanged() const
	{
		return Detail::MakeOperator<T>(*this, [](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::DistinctUntilChangedObserver<T>>(std::move(observer));
		});
	}

	template <class T>
	template <class Accumulator>
	Observable<T> Observable<T>::Scan(Accumulator accumulator) const
	{
		return Detail::MakeOperator<T>(*this, [accumulator = std::move(accumulator)](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::ScanObserver<T, Accumulator>>(std::move(observer), accumulator);
		});
	}

	template <class T>
	template <class TAccumulate, class Accumulator>
	Observable<TAccumulate> Observable<T>::Scan(TAccumulate seed, Accumulator accumulator) const
	{
		return Detail::MakeOperator<TAccumulate>(*this, [seed = std::move(seed), accumulator = std::move(accumulator)](std::shared_ptr<Observer<TAccumulate>> observer) {
			return Detail::MakeShared<Detail::ScanSeedObserver<T, TAccumulate, Accumulator>>(std::move(observer), seed, accumulator);
		});
	}

	template <class T>
	Observable<PairwiseValue<T>> Observable<T>::Pairwise() const
	{
		return Detail::MakeOperator<PairwiseValue<T>>(*this, [](std::shared_ptr<Observer<PairwiseValue<T>>> observer) {
			return Detail::MakeShared<Detail::PairwiseObserver<T>>(std::move(observer));
		});
	}

	template <class T>
	Observable<T> Observable<T>::Prepend(T value) const
	{
		ThrowIfNull();
		return Observable<T>{ Detail::MakeShared<Detail::PrependObservable<T>>(*this, std::move(value)) };
	}

	template <class T>
	Observable<Unit> Observable<T>::AsUnitObservable() const
	{
		return Select([](const T&) { return Unit::Default; });
	}

	template <class T>
	Observable<T> Observable<T>::Merge(Observable<T> other) const
	{
		ThrowIfNull();
		return Observable<T>{ Detail::MakeShared<Detail::MergeObservable<T>>(std::vector<Observable<T>>{ *this, std::move(other) }) };
	}

	template <class T>
	Observable<T> Observable<T>::ThrottleFirst(TimeSpan timeSpan, std::shared_ptr<TimeProvider> timeProvider) const
	{
		auto provider = Detail::OrDefault(std::move(timeProvider));
		return Detail::MakeOperator<T>(*this, [timeSpan, provider](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::ThrottleFirstObserver<T>>(std::move(observer), timeSpan, provider);
		});
	}

	template <class T>
	Observable<T> Observable<T>::ThrottleFirstFrame(int frameCount, std::shared_ptr<FrameProvider> frameProvider) const
	{
		auto provider = Detail::OrDefault(std::move(frameProvider));
		return Detail::MakeOperator<T>(*this, [frameCount, provider](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::ThrottleFirstFrameObserver<T>>(std::move(observer), frameCount, provider);
		});
	}

	template <class T>
	Observable<T> Observable<T>::Debounce(TimeSpan timeSpan, std::shared_ptr<TimeProvider> timeProvider) const
	{
		auto provider = Detail::OrDefault(std::move(timeProvider));
		return Detail::MakeOperator<T>(*this, [timeSpan, provider](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::DebounceObserver<T>>(std::move(observer), timeSpan, provider);
		});
	}

	template <class T>
	Observable<T> Observable<T>::DebounceFrame(int frameCount, std::shared_ptr<FrameProvider> frameProvider) const
	{
		auto provider = Detail::OrDefault(std::move(frameProvider));
		return Detail::MakeOperator<T>(*this, [frameCount, provider](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::DebounceFrameObserver<T>>(std::move(observer), frameCount, provider);
		});
	}

	template <class T>
	Observable<T> Observable<T>::DelayFrame(int frameCount, std::shared_ptr<FrameProvider> frameProvider) const
	{
		auto provider = Detail::OrDefault(std::move(frameProvider));
		return Detail::MakeOperator<T>(*this, [frameCount, provider](std::shared_ptr<Observer<T>> observer) {
			return Detail::MakeShared<Detail::DelayFrameObserver<T>>(std::move(observer), frameCount, provider);
		});
	}
}
