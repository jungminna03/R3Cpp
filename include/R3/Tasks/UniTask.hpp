// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3) and the UniTask model (https://github.com/Cysharp/UniTask)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <coroutine>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>
#include "R3/CancellationToken.hpp"
#include "R3/Exceptions.hpp"
#include "R3/ObservableSystem.hpp"

// UniTask<T>: an awaitable, hot (starts immediately), single-threaded task driven by a FrameProvider / TimeProvider
// instead of a thread pool. Write `UniTask<int> FooAsync() { co_await ...; co_return 1; }` and `co_await` it.
//
//   - UniTask<>        == UniTask<void>   (C#: UniTask)
//   - UniTask<>::Delay(1s, ct), UniTask<>::Yield(ct), UniTask<>::WhenAll(...)  (C#: UniTask.Delay / Yield / WhenAll)
//   - Like C#, a running async function keeps running even if you drop its UniTask; stop it with a CancellationToken.
//     Use Forget() for fire-and-forget so that exceptions are reported to UniTaskScheduler.

namespace R3
{
	template <class T = void>
	class UniTask;

	enum class UniTaskStatus
	{
		Pending,
		Succeeded,
		Faulted,
		Canceled,
	};

	// Where exceptions of un-awaited / forgotten tasks go (UniTask: UniTaskScheduler).
	class UniTaskScheduler
	{
	public:
		// Empty = forward to ObservableSystem's unhandled-exception handler.
		inline static std::function<void(std::exception_ptr)> UnobservedTaskException;

		// When false (default), canceled tasks are not reported.
		inline static bool PropagateOperationCanceledException = false;

		static void PublishUnobservedTaskException(std::exception_ptr error)
		{
			if (!PropagateOperationCanceledException && IsOperationCanceled(error))
			{
				return;
			}
			Detail::RecordError(&Detail::DiagnosticsState::unobservedTaskExceptions, "unobserved UniTask exception: " + ExceptionMessage(error));
			try
			{
				if (UnobservedTaskException)
				{
					UnobservedTaskException(std::move(error));
				}
				else
				{
					ObservableSystem::GetUnhandledExceptionHandler()(std::move(error));
				}
			}
			catch (...)
			{
			}
		}
	};

	namespace Detail
	{
		template <class T>
		using TaskStorage = std::conditional_t<std::is_void_v<T>, std::monostate, T>;

		// Shared state of a UniTask: status, result, and who to resume when it completes.
		template <class T>
		class UniTaskCore : public TaskTag
		{
		public:
			UniTaskCore() = default;
			UniTaskCore(const UniTaskCore&) = delete;
			UniTaskCore& operator=(const UniTaskCore&) = delete;

			~UniTaskCore()
			{
				if ((m_status == UniTaskStatus::Faulted || m_status == UniTaskStatus::Canceled) && !m_observed)
				{
					UniTaskScheduler::PublishUnobservedTaskException(m_exception);
				}
			}

			UniTaskStatus Status() const noexcept { return m_status; }
			bool IsCompleted() const noexcept { return m_status != UniTaskStatus::Pending; }

			bool TrySetResult(TaskStorage<T> value = {})
			{
				if (IsCompleted())
				{
					return false;
				}
				if constexpr (!std::is_void_v<T>)
				{
					m_value.emplace(std::move(value));
				}
				Complete(UniTaskStatus::Succeeded);
				return true;
			}

			bool TrySetException(std::exception_ptr error)
			{
				if (IsCompleted())
				{
					return false;
				}
				m_exception = std::move(error);
				Complete(IsOperationCanceled(m_exception) ? UniTaskStatus::Canceled : UniTaskStatus::Faulted);
				return true;
			}

			bool TrySetCanceled()
			{
				return TrySetException(std::make_exception_ptr(OperationCanceledException{}));
			}

			// Runs continuation when completed (right now if already completed).
			void AddContinuation(std::function<void()> continuation)
			{
				if (IsCompleted())
				{
					Invoke(continuation);
					return;
				}
				m_continuations.push_back(std::move(continuation));
			}

			T GetResult()
			{
				m_observed = true;
				switch (m_status)
				{
				case UniTaskStatus::Succeeded:
					if constexpr (std::is_void_v<T>)
					{
						return;
					}
					else if constexpr (std::is_copy_constructible_v<T>)
					{
						return *m_value;
					}
					else
					{
						return std::move(*m_value);
					}
				case UniTaskStatus::Faulted:
				case UniTaskStatus::Canceled:
					std::rethrow_exception(m_exception);
				default:
					throw InvalidOperationException{ "UniTask is not completed yet." };
				}
			}

			// Marks the result as handled without reading it (prevents unobserved-exception reports).
			void MarkObserved() noexcept { m_observed = true; }

			const std::exception_ptr& Exception() const noexcept { return m_exception; }

			void Forget()
			{
				if (m_forgotten)
				{
					return;
				}
				m_forgotten = true;
				if (IsCompleted())
				{
					ReportIfForgottenAndFailed();
				}
			}

		private:
			void Complete(UniTaskStatus status)
			{
				m_status = status;
				ReportIfForgottenAndFailed();
				auto continuations = std::exchange(m_continuations, {});
				for (auto& continuation : continuations)
				{
					Invoke(continuation);
				}
			}

			void ReportIfForgottenAndFailed()
			{
				if (m_forgotten && !m_observed && (m_status == UniTaskStatus::Faulted || m_status == UniTaskStatus::Canceled))
				{
					m_observed = true;
					UniTaskScheduler::PublishUnobservedTaskException(m_exception);
				}
			}

			static void Invoke(std::function<void()>& continuation) noexcept
			{
				try
				{
					continuation();
				}
				catch (...)
				{
					PublishUnhandledException(std::current_exception());
				}
			}

			UniTaskStatus m_status = UniTaskStatus::Pending;
			std::optional<TaskStorage<T>> m_value;
			std::exception_ptr m_exception;
			std::vector<std::function<void()>> m_continuations;
			bool m_observed = false;
			bool m_forgotten = false;
		};

		template <class T>
		class UniTaskPromise;

		// Static members of UniTask (C#: UniTask.Delay, UniTask.Yield ...). Call them as UniTask<>::Xxx.
		struct UniTaskStatics
		{
			// C#: UniTask.CompletedTask (static readonly field)
			static const UniTask<void> CompletedTask;

			template <class V>
			static UniTask<std::decay_t<V>> FromResult(V&& value);

			template <class V = void>
			static UniTask<V> FromException(std::exception_ptr error);

			template <class V = void>
			static UniTask<V> FromCanceled(CancellationToken cancellationToken = {});

			// Completes on the next frame of the FrameProvider (UniTask.Yield / NextFrame).
			static UniTask<void> Yield(CancellationToken cancellationToken = {});
			static UniTask<void> Yield(std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken = {});
			static UniTask<void> NextFrame(CancellationToken cancellationToken = {});
			static UniTask<void> NextFrame(std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken = {});

			// Completes after `frameCount` frames (0 = immediately).
			static UniTask<void> DelayFrame(int frameCount, CancellationToken cancellationToken = {});
			static UniTask<void> DelayFrame(int frameCount, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken = {});

			// Completes after `delay` on the TimeProvider's clock (<= 0 = immediately).
			static UniTask<void> Delay(TimeSpan delay, CancellationToken cancellationToken = {});
			static UniTask<void> Delay(TimeSpan delay, std::shared_ptr<TimeProvider> timeProvider, CancellationToken cancellationToken = {});
			static UniTask<void> Delay(int millisecondsDelay, CancellationToken cancellationToken = {});

			// Checks the predicate once per frame, starting next frame.
			static UniTask<void> WaitUntil(std::function<bool()> predicate, CancellationToken cancellationToken = {});
			static UniTask<void> WaitUntil(std::function<bool()> predicate, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken = {});
			static UniTask<void> WaitWhile(std::function<bool()> predicate, CancellationToken cancellationToken = {});
			static UniTask<void> WaitWhile(std::function<bool()> predicate, std::shared_ptr<FrameProvider> frameProvider, CancellationToken cancellationToken = {});

			// Never completes successfully; completes as canceled when the token is canceled.
			static UniTask<void> WaitUntilCanceled(CancellationToken cancellationToken);

			// Waits for all. The first failure (in argument order) is rethrown after all completed.
			static UniTask<void> WhenAll(std::vector<UniTask<void>> tasks);
			template <class V>
			static UniTask<std::vector<V>> WhenAll(std::vector<UniTask<V>> tasks);
			template <class... Ts>
			static auto WhenAll(UniTask<Ts>... tasks);

			// Completes when the first one completes: its index (and value). A failure of the first one is rethrown.
			static UniTask<int> WhenAny(std::vector<UniTask<void>> tasks);
			template <class V>
			static UniTask<std::pair<int, V>> WhenAny(std::vector<UniTask<V>> tasks);
			template <class... Ts>
			static auto WhenAny(UniTask<Ts>... tasks);
		};
	}

	template <class T>
	class [[nodiscard]] UniTask : public Detail::UniTaskStatics
	{
	public:
		using promise_type = Detail::UniTaskPromise<T>;
		using ValueType = T;
		using Core = Detail::UniTaskCore<T>;

		// A default UniTask is already completed (C#: default(UniTask)), with T{} as its value.
		UniTask() noexcept = default;

		explicit UniTask(std::shared_ptr<Core> core) noexcept
			: m_core{ std::move(core) } {}

		UniTaskStatus Status() const noexcept { return m_core ? m_core->Status() : UniTaskStatus::Succeeded; }
		bool IsCompleted() const noexcept { return !m_core || m_core->IsCompleted(); }

		// The result of a completed task (rethrows failures). Throws InvalidOperationException while pending.
		T GetResult() const
		{
			if (!m_core)
			{
				if constexpr (std::is_void_v<T>)
				{
					return;
				}
				else
				{
					return T{};
				}
			}
			return m_core->GetResult();
		}

		// Fire and forget: failures are reported to UniTaskScheduler instead of being lost.
		void Forget() const
		{
			if (m_core)
			{
				m_core->Forget();
			}
		}

		// A task that completes as canceled when the token is canceled, without stopping this one.
		UniTask AttachExternalCancellation(CancellationToken cancellationToken) const
		{
			if (!cancellationToken.CanBeCanceled() || IsCompleted())
			{
				return *this;
			}
			auto proxy = Detail::MakeShared<Core>();
			auto registration = Detail::MakeShared<CancellationTokenRegistration>(cancellationToken.Register([proxy] { proxy->TrySetCanceled(); }));
			// The continuation lives inside m_core: never capture m_core strongly (a task that never completes would keep itself alive).
			Core* source = m_core.get();
			m_core->AddContinuation([source, proxy, registration] {
				registration->Dispose();
				Forward(*source, *proxy);
			});
			return UniTask{ proxy };
		}

		// Drops the value.
		UniTask<void> AsUniTask() const;

		// UniTask: Preserve() allows awaiting more than once. R3Cpp tasks can always be awaited many times, so this returns itself.
		UniTask Preserve() const noexcept { return *this; }

		const std::shared_ptr<Core>& GetCore() const noexcept { return m_core; }

		struct Awaiter
		{
			std::shared_ptr<Core> core;

			bool await_ready() const noexcept { return !core || core->IsCompleted(); }

			void await_suspend(std::coroutine_handle<> continuation) const
			{
				core->AddContinuation([continuation] { continuation.resume(); });
			}

			T await_resume() const
			{
				if (!core)
				{
					if constexpr (std::is_void_v<T>)
					{
						return;
					}
					else
					{
						return T{};
					}
				}
				return core->GetResult();
			}
		};

		Awaiter operator co_await() const noexcept { return Awaiter{ m_core }; }

		// Copies the outcome of `source` into `destination`.
		template <class U>
		static void Forward(Detail::UniTaskCore<U>& source, Detail::UniTaskCore<U>& destination)
		{
			try
			{
				if constexpr (std::is_void_v<U>)
				{
					source.GetResult();
					destination.TrySetResult();
				}
				else
				{
					destination.TrySetResult(source.GetResult());
				}
			}
			catch (...)
			{
				destination.TrySetException(std::current_exception());
			}
		}

	private:
		std::shared_ptr<Core> m_core;
	};

	namespace Detail
	{
		template <class T>
		class UniTaskPromiseBase
		{
		public:
			std::suspend_never initial_suspend() noexcept { return {}; } // hot, like C# async methods

			struct FinalAwaiter
			{
				bool await_ready() const noexcept { return false; }

				template <class Promise>
				void await_suspend(std::coroutine_handle<Promise> handle) const noexcept
				{
					// Move everything we need onto the native stack, free the frame, then complete the task.
					// Completing after the frame is gone matches C#: `using`/finally blocks run before awaiters resume.
					Promise& promise = handle.promise();
					std::shared_ptr<UniTaskCore<T>> core = std::move(promise.m_core);
					std::exception_ptr error = std::move(promise.m_exception);
					if (error)
					{
						handle.destroy();
						core->TrySetException(std::move(error));
						return;
					}
					if constexpr (std::is_void_v<T>)
					{
						handle.destroy();
						core->TrySetResult();
					}
					else
					{
						TaskStorage<T> value = std::move(*promise.m_value);
						handle.destroy();
						core->TrySetResult(std::move(value));
					}
				}

				void await_resume() const noexcept {}
			};

			FinalAwaiter final_suspend() noexcept { return {}; }

			void unhandled_exception() noexcept { m_exception = std::current_exception(); }

			UniTask<T> get_return_object() { return UniTask<T>{ m_core }; }

			std::shared_ptr<UniTaskCore<T>> m_core = Detail::MakeShared<UniTaskCore<T>>();
			std::exception_ptr m_exception;
		};

		template <class T>
		class UniTaskPromise final : public UniTaskPromiseBase<T>
		{
		public:
			template <class U = T>
			void return_value(U&& value)
			{
				m_value.emplace(std::forward<U>(value));
			}

			std::optional<T> m_value;
		};

		template <>
		class UniTaskPromise<void> final : public UniTaskPromiseBase<void>
		{
		public:
			void return_void() noexcept {}
		};
	}

	template <class T>
	UniTask<void> UniTask<T>::AsUniTask() const
	{
		if constexpr (std::is_void_v<T>)
		{
			return *this;
		}
		else
		{
			if (!m_core)
			{
				return UniTask<void>{};
			}
			auto proxy = Detail::MakeShared<Detail::UniTaskCore<void>>();
			Core* source = m_core.get(); // see AttachExternalCancellation
			m_core->AddContinuation([source, proxy] {
				try
				{
					source->GetResult();
					proxy->TrySetResult();
				}
				catch (...)
				{
					proxy->TrySetException(std::current_exception());
				}
			});
			return UniTask<void>{ proxy };
		}
	}

	// A UniTask you complete by hand (UniTask: UniTaskCompletionSource<T>). Copies share the same task.
	template <class T = void>
	class UniTaskCompletionSource
	{
	public:
		UniTaskCompletionSource()
			: m_core{ Detail::MakeShared<Detail::UniTaskCore<T>>() } {}

		UniTask<T> Task() const noexcept { return UniTask<T>{ m_core }; }

		template <class U = T>
			requires(!std::is_void_v<U>)
		bool TrySetResult(U value) const
		{
			return m_core->TrySetResult(std::move(value));
		}

		bool TrySetResult() const
			requires std::is_void_v<T>
		{
			return m_core->TrySetResult();
		}

		bool TrySetException(std::exception_ptr error) const { return m_core->TrySetException(std::move(error)); }
		bool TrySetCanceled() const { return m_core->TrySetCanceled(); }

		UniTaskStatus Status() const noexcept { return m_core->Status(); }

	private:
		std::shared_ptr<Detail::UniTaskCore<T>> m_core;
	};
}

#include "R3/Tasks/UniTaskFactory.hpp"
