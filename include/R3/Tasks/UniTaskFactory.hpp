// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3) and the UniTask model (https://github.com/Cysharp/UniTask)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <tuple>
#include "R3/Tasks/UniTask.hpp"

namespace R3
{
	namespace Detail
	{
		// Completes `core` when isDone(frameCount) returns true (checked once per frame). Stops when the core completes
		// (e.g. canceled through the token).
		class FrameWaitWorkItem final : public IFrameRunnerWorkItem
		{
		public:
			FrameWaitWorkItem(std::shared_ptr<UniTaskCore<void>> core, std::function<bool(std::int64_t)> isDone)
				: m_core{ std::move(core) }, m_isDone{ std::move(isDone) } {}

			void SetRegistration(CancellationTokenRegistration registration) { m_registration = std::move(registration); }

			bool MoveNext(std::int64_t frameCount) override
			{
				if (m_core->IsCompleted())
				{
					return false;
				}
				bool done = false;
				try
				{
					done = m_isDone(frameCount);
				}
				catch (...)
				{
					m_registration.Dispose();
					m_core->TrySetException(std::current_exception());
					return false;
				}
				if (done)
				{
					m_registration.Dispose();
					m_core->TrySetResult();
					return false;
				}
				return true;
			}

		private:
			std::shared_ptr<UniTaskCore<void>> m_core;
			std::function<bool(std::int64_t)> m_isDone;
			CancellationTokenRegistration m_registration;
		};

		inline UniTask<void> WaitFrames(const std::shared_ptr<FrameProvider>& frameProvider, CancellationToken cancellationToken,
			std::function<bool(std::int64_t)> isDone)
		{
			if (cancellationToken.IsCancellationRequested())
			{
				return UniTaskStatics::FromCanceled();
			}
			auto core = Detail::MakeShared<UniTaskCore<void>>();
			auto item = Detail::MakeShared<FrameWaitWorkItem>(core, std::move(isDone));
			if (cancellationToken.CanBeCanceled())
			{
				std::weak_ptr<UniTaskCore<void>> weakCore = core;
				item->SetRegistration(cancellationToken.Register([weakCore] {
					if (auto c = weakCore.lock())
					{
						c->TrySetCanceled();
					}
				}));
			}
			frameProvider->Register(item);
			return UniTask<void>{ core };
		}

		template <class Tuple, std::size_t... I>
		auto CollectResults(Tuple& tasks, std::index_sequence<I...>)
		{
			return std::make_tuple(std::get<I>(tasks).GetResult()...);
		}
	}

	inline const UniTask<void> Detail::UniTaskStatics::CompletedTask{};

	template <class V>
	UniTask<std::decay_t<V>> Detail::UniTaskStatics::FromResult(V&& value)
	{
		auto core = Detail::MakeShared<UniTaskCore<std::decay_t<V>>>();
		core->TrySetResult(std::forward<V>(value));
		return UniTask<std::decay_t<V>>{ core };
	}

	template <class V>
	UniTask<V> Detail::UniTaskStatics::FromException(std::exception_ptr error)
	{
		auto core = Detail::MakeShared<UniTaskCore<V>>();
		core->TrySetException(std::move(error));
		return UniTask<V>{ core };
	}

	template <class V>
	UniTask<V> Detail::UniTaskStatics::FromCanceled(CancellationToken)
	{
		auto core = Detail::MakeShared<UniTaskCore<V>>();
		core->TrySetCanceled();
		return UniTask<V>{ core };
	}

	inline UniTask<void> Detail::UniTaskStatics::Yield(CancellationToken cancellationToken)
	{
		return Yield(ObservableSystem::DefaultFrameProvider(), std::move(cancellationToken));
	}

	inline UniTask<void> Detail::UniTaskStatics::Yield(std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken)
	{
		return WaitFrames(frameProvider, std::move(cancellationToken), [](std::int64_t) { return true; });
	}

	inline UniTask<void> Detail::UniTaskStatics::NextFrame(CancellationToken cancellationToken)
	{
		return Yield(ObservableSystem::DefaultFrameProvider(), std::move(cancellationToken));
	}

	inline UniTask<void> Detail::UniTaskStatics::NextFrame(std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken)
	{
		return Yield(std::move(frameProvider), std::move(cancellationToken));
	}

	inline UniTask<void> Detail::UniTaskStatics::DelayFrame(int frameCount, CancellationToken cancellationToken)
	{
		return DelayFrame(frameCount, ObservableSystem::DefaultFrameProvider(), std::move(cancellationToken));
	}

	inline UniTask<void> Detail::UniTaskStatics::DelayFrame(int frameCount, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken)
	{
		if (cancellationToken.IsCancellationRequested())
		{
			return FromCanceled();
		}
		if (frameCount <= 0)
		{
			return CompletedTask;
		}
		auto remaining = Detail::MakeShared<int>(frameCount);
		return WaitFrames(frameProvider, std::move(cancellationToken), [remaining](std::int64_t) { return --*remaining <= 0; });
	}

	inline UniTask<void> Detail::UniTaskStatics::Delay(TimeSpan delay, CancellationToken cancellationToken)
	{
		return Delay(delay, ObservableSystem::DefaultTimeProvider(), std::move(cancellationToken));
	}

	inline UniTask<void> Detail::UniTaskStatics::Delay(int millisecondsDelay, CancellationToken cancellationToken)
	{
		return Delay(TimeSpan{ millisecondsDelay / 1000.0 }, std::move(cancellationToken));
	}

	inline UniTask<void> Detail::UniTaskStatics::Delay(TimeSpan delay, std::shared_ptr<TimeProvider> timeProvider, CancellationToken cancellationToken)
	{
		if (cancellationToken.IsCancellationRequested())
		{
			return FromCanceled();
		}
		if (delay.count() <= 0)
		{
			return CompletedTask;
		}

		struct DelayState
		{
			std::shared_ptr<ITimer> timer;
			CancellationTokenRegistration registration;

			void Release()
			{
				if (timer)
				{
					std::exchange(timer, nullptr)->Dispose();
				}
				std::exchange(registration, {}).Dispose();
			}
		};

		auto core = Detail::MakeShared<UniTaskCore<void>>();
		auto state = Detail::MakeShared<DelayState>();
		std::weak_ptr<DelayState> weakState = state;
		state->timer = timeProvider->CreateTimer([core, weakState] {
			if (auto s = weakState.lock())
			{
				s->Release();
			}
			core->TrySetResult();
		}, delay, InfiniteTimeSpan);
		if (cancellationToken.CanBeCanceled())
		{
			state->registration = cancellationToken.Register([core, weakState] {
				if (auto s = weakState.lock())
				{
					s->Release();
				}
				core->TrySetCanceled();
			});
		}
		// The task keeps the timer state alive until it completes.
		core->AddContinuation([state] { state->Release(); });
		return UniTask<void>{ core };
	}

	inline UniTask<void> Detail::UniTaskStatics::WaitUntil(std::function<bool()> predicate, CancellationToken cancellationToken)
	{
		return WaitUntil(std::move(predicate), ObservableSystem::DefaultFrameProvider(), std::move(cancellationToken));
	}

	inline UniTask<void> Detail::UniTaskStatics::WaitUntil(std::function<bool()> predicate, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken)
	{
		return WaitFrames(frameProvider, std::move(cancellationToken), [predicate = std::move(predicate)](std::int64_t) { return predicate(); });
	}

	inline UniTask<void> Detail::UniTaskStatics::WaitWhile(std::function<bool()> predicate, CancellationToken cancellationToken)
	{
		return WaitWhile(std::move(predicate), ObservableSystem::DefaultFrameProvider(), std::move(cancellationToken));
	}

	inline UniTask<void> Detail::UniTaskStatics::WaitWhile(std::function<bool()> predicate, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken)
	{
		return WaitFrames(frameProvider, std::move(cancellationToken), [predicate = std::move(predicate)](std::int64_t) { return !predicate(); });
	}

	inline UniTask<void> Detail::UniTaskStatics::WaitUntilCanceled(CancellationToken cancellationToken)
	{
		if (!cancellationToken.CanBeCanceled())
		{
			return UniTask<void>{ Detail::MakeShared<UniTaskCore<void>>() }; // never completes
		}
		auto core = Detail::MakeShared<UniTaskCore<void>>();
		cancellationToken.Register([core] { core->TrySetCanceled(); });
		return UniTask<void>{ core };
	}

	// ---- WhenAll ----

	inline UniTask<void> Detail::UniTaskStatics::WhenAll(std::vector<UniTask<void>> tasks)
	{
		auto core = Detail::MakeShared<UniTaskCore<void>>();
		auto shared = Detail::MakeShared<std::vector<UniTask<void>>>(std::move(tasks));
		auto remaining = Detail::MakeShared<std::size_t>(shared->size());
		if (*remaining == 0)
		{
			core->TrySetResult();
			return UniTask<void>{ core };
		}
		auto onOneCompleted = [core, shared, remaining] {
			if (--*remaining != 0)
			{
				return;
			}
			for (UniTask<void>& task : *shared)
			{
				try
				{
					task.GetResult();
				}
				catch (...)
				{
					core->TrySetException(std::current_exception());
					for (UniTask<void>& other : *shared)
					{
						if (other.GetCore())
						{
							other.GetCore()->MarkObserved();
						}
					}
					return;
				}
			}
			core->TrySetResult();
		};
		for (UniTask<void>& task : *shared)
		{
			if (task.GetCore())
			{
				task.GetCore()->AddContinuation(onOneCompleted);
			}
			else
			{
				onOneCompleted();
			}
		}
		return UniTask<void>{ core };
	}

	template <class V>
	UniTask<std::vector<V>> Detail::UniTaskStatics::WhenAll(std::vector<UniTask<V>> tasks)
	{
		std::vector<UniTask<void>> voids;
		voids.reserve(tasks.size());
		for (const UniTask<V>& task : tasks)
		{
			voids.push_back(task.AsUniTask());
		}
		auto core = Detail::MakeShared<UniTaskCore<std::vector<V>>>();
		auto all = WhenAll(std::move(voids));
		all.GetCore() ? all.GetCore()->AddContinuation([core, all, tasks = std::move(tasks)] {
			try
			{
				all.GetResult();
				std::vector<V> results;
				results.reserve(tasks.size());
				for (const UniTask<V>& task : tasks)
				{
					results.push_back(task.GetResult());
				}
				core->TrySetResult(std::move(results));
			}
			catch (...)
			{
				core->TrySetException(std::current_exception());
			}
		}) : void(core->TrySetResult({}));
		return UniTask<std::vector<V>>{ core };
	}

	template <class... Ts>
	auto Detail::UniTaskStatics::WhenAll(UniTask<Ts>... tasks)
	{
		if constexpr ((std::is_void_v<Ts> && ...))
		{
			return WhenAll(std::vector<UniTask<void>>{ std::move(tasks)... });
		}
		else
		{
			static_assert(((!std::is_void_v<Ts>) && ...), "WhenAll: mix of UniTask<> and UniTask<T> is not supported. Use AsUniTask() on the valued ones.");
			using Result = std::tuple<Ts...>;
			auto core = Detail::MakeShared<UniTaskCore<Result>>();
			auto all = WhenAll(std::vector<UniTask<void>>{ tasks.AsUniTask()... });
			auto holder = Detail::MakeShared<std::tuple<UniTask<Ts>...>>(std::move(tasks)...);
			all.GetCore()->AddContinuation([core, all, holder] {
				try
				{
					all.GetResult();
					core->TrySetResult(CollectResults(*holder, std::index_sequence_for<Ts...>{}));
				}
				catch (...)
				{
					core->TrySetException(std::current_exception());
				}
			});
			return UniTask<Result>{ core };
		}
	}

	// ---- WhenAny ----

	inline UniTask<int> Detail::UniTaskStatics::WhenAny(std::vector<UniTask<void>> tasks)
	{
		auto core = Detail::MakeShared<UniTaskCore<int>>();
		auto shared = Detail::MakeShared<std::vector<UniTask<void>>>(std::move(tasks));
		for (int i = 0; i < static_cast<int>(shared->size()); ++i)
		{
			auto onCompleted = [core, shared, i] {
				if (core->IsCompleted())
				{
					return;
				}
				try
				{
					(*shared)[i].GetResult();
					core->TrySetResult(i);
				}
				catch (...)
				{
					core->TrySetException(std::current_exception());
				}
			};
			if ((*shared)[i].GetCore())
			{
				(*shared)[i].GetCore()->AddContinuation(onCompleted);
			}
			else
			{
				onCompleted();
			}
		}
		return UniTask<int>{ core };
	}

	template <class V>
	UniTask<std::pair<int, V>> Detail::UniTaskStatics::WhenAny(std::vector<UniTask<V>> tasks)
	{
		auto core = Detail::MakeShared<UniTaskCore<std::pair<int, V>>>();
		auto shared = Detail::MakeShared<std::vector<UniTask<V>>>(std::move(tasks));
		for (int i = 0; i < static_cast<int>(shared->size()); ++i)
		{
			auto onCompleted = [core, shared, i] {
				if (core->IsCompleted())
				{
					return;
				}
				try
				{
					core->TrySetResult(std::pair<int, V>{ i, (*shared)[i].GetResult() });
				}
				catch (...)
				{
					core->TrySetException(std::current_exception());
				}
			};
			if ((*shared)[i].GetCore())
			{
				(*shared)[i].GetCore()->AddContinuation(onCompleted);
			}
			else
			{
				onCompleted();
			}
		}
		return UniTask<std::pair<int, V>>{ core };
	}

	template <class... Ts>
	auto Detail::UniTaskStatics::WhenAny(UniTask<Ts>... tasks)
	{
		if constexpr ((std::is_void_v<Ts> && ...))
		{
			return WhenAny(std::vector<UniTask<void>>{ std::move(tasks)... });
		}
		else
		{
			static_assert(((!std::is_void_v<Ts>) && ...), "WhenAny: mix of UniTask<> and UniTask<T> is not supported. Use AsUniTask() on the valued ones.");
			using Result = std::tuple<int, std::optional<Ts>...>;
			auto core = Detail::MakeShared<UniTaskCore<Result>>();
			auto holder = Detail::MakeShared<std::tuple<UniTask<Ts>...>>(std::move(tasks)...);
			[&]<std::size_t... I>(std::index_sequence<I...>) {
				(([&] {
					auto onCompleted = [core, holder] {
						if (core->IsCompleted())
						{
							return;
						}
						try
						{
							Result result{};
							std::get<0>(result) = static_cast<int>(I);
							std::get<I + 1>(result) = std::get<I>(*holder).GetResult();
							core->TrySetResult(std::move(result));
						}
						catch (...)
						{
							core->TrySetException(std::current_exception());
						}
					};
					if (std::get<I>(*holder).GetCore())
					{
						std::get<I>(*holder).GetCore()->AddContinuation(onCompleted);
					}
					else
					{
						onCompleted();
					}
				}()), ...);
			}(std::index_sequence_for<Ts...>{});
			return UniTask<Result>{ core };
		}
	}
}
