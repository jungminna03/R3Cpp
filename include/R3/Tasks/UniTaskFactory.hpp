// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3) and the UniTask model (https://github.com/Cysharp/UniTask)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <array>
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
		std::weak_ptr<UniTaskCore<void>> weakCore = core; // the timer must not own the task (that would be a cycle)
		state->timer = timeProvider->CreateTimer([weakCore, weakState] {
			if (auto s = weakState.lock())
			{
				s->Release();
			}
			if (auto c = weakCore.lock())
			{
				c->TrySetResult();
			}
		}, delay, InfiniteTimeSpan);
		if (cancellationToken.CanBeCanceled())
		{
			state->registration = cancellationToken.Register([weakCore, weakState] {
				if (auto s = weakState.lock())
				{
					s->Release();
				}
				if (auto c = weakCore.lock())
				{
					c->TrySetCanceled();
				}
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

	// ---- WhenAll / WhenAny ----
	// A continuation is stored inside the task it waits for. It must never hold that task strongly (or a list of tasks that
	// contains it): a task that never completes would keep itself alive forever. So each continuation only reads its source
	// while the source is invoking it, and results are copied into a separate state.

	namespace Detail
	{
		// Calls onCompleted(index, sourceCore) when each task completes (right away for already-completed / default tasks).
		template <class V, class OnCompleted>
		void ForEachCompletion(const std::vector<UniTask<V>>& tasks, OnCompleted onCompleted)
		{
			for (std::size_t i = 0; i < tasks.size(); ++i)
			{
				if (const auto& core = tasks[i].GetCore())
				{
					UniTaskCore<V>* source = core.get(); // valid while the source invokes its continuations
					core->AddContinuation([onCompleted, i, source] { onCompleted(i, source); });
				}
				else
				{
					onCompleted(i, static_cast<UniTaskCore<V>*>(nullptr));
				}
			}
		}

		// Reads a completed source (nullptr = a default UniTask: completed with V{}). Returns the error, if any.
		template <class V>
		std::exception_ptr ReadInto(UniTaskCore<V>* source, std::optional<TaskStorage<V>>& slot)
		{
			try
			{
				if constexpr (std::is_void_v<V>)
				{
					if (source)
					{
						source->GetResult();
					}
					slot.emplace();
				}
				else
				{
					slot.emplace(source ? source->GetResult() : V{});
				}
				return nullptr;
			}
			catch (...)
			{
				return std::current_exception();
			}
		}

		template <class V>
		struct WhenAllState
		{
			std::size_t remaining = 0;
			std::vector<std::optional<TaskStorage<V>>> values;
			std::vector<std::exception_ptr> errors;
		};

		template <class V, class Finish>
		void RunWhenAll(std::vector<UniTask<V>> tasks, Finish finish)
		{
			auto state = Detail::MakeShared<WhenAllState<V>>();
			state->remaining = tasks.size();
			state->values.resize(tasks.size());
			state->errors.resize(tasks.size());
			if (tasks.empty())
			{
				finish(*state);
				return;
			}
			ForEachCompletion(tasks, [state, finish](std::size_t index, UniTaskCore<V>* source) {
				state->errors[index] = ReadInto<V>(source, state->values[index]);
				if (--state->remaining == 0)
				{
					finish(*state);
				}
			});
		}

		// The first failure in argument order, or nullptr.
		inline std::exception_ptr FirstError(const std::vector<std::exception_ptr>& errors)
		{
			for (const std::exception_ptr& error : errors)
			{
				if (error)
				{
					return error;
				}
			}
			return nullptr;
		}
	}

	inline UniTask<void> Detail::UniTaskStatics::WhenAll(std::vector<UniTask<void>> tasks)
	{
		auto core = Detail::MakeShared<UniTaskCore<void>>();
		Detail::RunWhenAll<void>(std::move(tasks), [core](Detail::WhenAllState<void>& state) {
			if (const std::exception_ptr error = Detail::FirstError(state.errors))
			{
				core->TrySetException(error);
				return;
			}
			core->TrySetResult();
		});
		return UniTask<void>{ core };
	}

	template <class V>
	UniTask<std::vector<V>> Detail::UniTaskStatics::WhenAll(std::vector<UniTask<V>> tasks)
	{
		auto core = Detail::MakeShared<UniTaskCore<std::vector<V>>>();
		Detail::RunWhenAll<V>(std::move(tasks), [core](Detail::WhenAllState<V>& state) {
			if (const std::exception_ptr error = Detail::FirstError(state.errors))
			{
				core->TrySetException(error);
				return;
			}
			std::vector<V> results;
			results.reserve(state.values.size());
			for (auto& value : state.values)
			{
				results.push_back(std::move(*value));
			}
			core->TrySetResult(std::move(results));
		});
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
			struct State
			{
				std::size_t remaining = sizeof...(Ts);
				std::tuple<std::optional<Ts>...> values;
				std::array<std::exception_ptr, sizeof...(Ts)> errors{};
			};
			auto core = Detail::MakeShared<UniTaskCore<Result>>();
			auto state = Detail::MakeShared<State>();
			const auto finish = [core, state] {
				for (const std::exception_ptr& error : state->errors)
				{
					if (error)
					{
						core->TrySetException(error);
						return;
					}
				}
				core->TrySetResult(std::apply([](auto&... values) { return Result{ std::move(*values)... }; }, state->values));
			};
			const auto holder = std::make_tuple(std::move(tasks)...);
			[&]<std::size_t... I>(std::index_sequence<I...>) {
				(([&] {
					using V = std::tuple_element_t<I, std::tuple<Ts...>>;
					const auto onCompleted = [state, finish](UniTaskCore<V>* source) {
						state->errors[I] = Detail::ReadInto<V>(source, std::get<I>(state->values));
						if (--state->remaining == 0)
						{
							finish();
						}
					};
					if (const auto& source = std::get<I>(holder).GetCore())
					{
						UniTaskCore<V>* raw = source.get();
						source->AddContinuation([onCompleted, raw] { onCompleted(raw); });
					}
					else
					{
						onCompleted(nullptr);
					}
				}()), ...);
			}(std::index_sequence_for<Ts...>{});
			return UniTask<Result>{ core };
		}
	}

	inline UniTask<int> Detail::UniTaskStatics::WhenAny(std::vector<UniTask<void>> tasks)
	{
		auto core = Detail::MakeShared<UniTaskCore<int>>();
		Detail::ForEachCompletion(tasks, [core](std::size_t index, UniTaskCore<void>* source) {
			if (core->IsCompleted())
			{
				if (source)
				{
					source->MarkObserved(); // the loser's outcome is not interesting
				}
				return;
			}
			std::optional<std::monostate> slot;
			if (const std::exception_ptr error = Detail::ReadInto<void>(source, slot))
			{
				core->TrySetException(error);
				return;
			}
			core->TrySetResult(static_cast<int>(index));
		});
		return UniTask<int>{ core };
	}

	template <class V>
	UniTask<std::pair<int, V>> Detail::UniTaskStatics::WhenAny(std::vector<UniTask<V>> tasks)
	{
		auto core = Detail::MakeShared<UniTaskCore<std::pair<int, V>>>();
		Detail::ForEachCompletion(tasks, [core](std::size_t index, UniTaskCore<V>* source) {
			if (core->IsCompleted())
			{
				if (source)
				{
					source->MarkObserved();
				}
				return;
			}
			std::optional<V> slot;
			if (const std::exception_ptr error = Detail::ReadInto<V>(source, slot))
			{
				core->TrySetException(error);
				return;
			}
			core->TrySetResult(std::pair<int, V>{ static_cast<int>(index), std::move(*slot) });
		});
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
			const auto holder = std::make_tuple(std::move(tasks)...);
			[&]<std::size_t... I>(std::index_sequence<I...>) {
				(([&] {
					using V = std::tuple_element_t<I, std::tuple<Ts...>>;
					const auto onCompleted = [core](UniTaskCore<V>* source) {
						if (core->IsCompleted())
						{
							if (source)
							{
								source->MarkObserved();
							}
							return;
						}
						std::optional<V> slot;
						if (const std::exception_ptr error = Detail::ReadInto<V>(source, slot))
						{
							core->TrySetException(error);
							return;
						}
						Result result{};
						std::get<0>(result) = static_cast<int>(I);
						std::get<I + 1>(result) = std::move(*slot);
						core->TrySetResult(std::move(result));
					};
					if (const auto& source = std::get<I>(holder).GetCore())
					{
						UniTaskCore<V>* raw = source.get();
						source->AddContinuation([onCompleted, raw] { onCompleted(raw); });
					}
					else
					{
						onCompleted(nullptr);
					}
				}()), ...);
			}(std::index_sequence_for<Ts...>{});
			return UniTask<Result>{ core };
		}
	}
}
