// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>
#include "R3/Disposable.hpp"
#include "R3/Exceptions.hpp"

// .NET's System.Threading cancellation, single-threaded (all callbacks run on the thread that calls Cancel()).

namespace R3
{
	namespace Detail
	{
		struct CancellationState
		{
			struct Callback
			{
				std::uint64_t id;
				std::function<void()> callback;
			};

			bool canceled = false;
			std::uint64_t nextId = 1;
			std::vector<Callback> callbacks;
			std::vector<Disposable> linkedRegistrations; // registrations on parent tokens (linked sources)

			void Cancel()
			{
				if (canceled)
				{
					return;
				}
				canceled = true;

				// .NET runs callbacks in LIFO order. Keep the state alive while callbacks run.
				auto pending = std::exchange(callbacks, {});
				std::exception_ptr firstError;
				for (auto it = pending.rbegin(); it != pending.rend(); ++it)
				{
					try
					{
						it->callback();
					}
					catch (...)
					{
						if (!firstError)
						{
							firstError = std::current_exception();
						}
					}
				}
				for (const Disposable& registration : std::exchange(linkedRegistrations, {}))
				{
					registration.Dispose();
				}
				if (firstError)
				{
					std::rethrow_exception(firstError);
				}
			}

			void Unregister(std::uint64_t id)
			{
				for (auto it = callbacks.begin(); it != callbacks.end(); ++it)
				{
					if (it->id == id)
					{
						callbacks.erase(it);
						return;
					}
				}
			}
		};

		class CancellationRegistrationDisposable final : public IDisposable
		{
		public:
			CancellationRegistrationDisposable(std::weak_ptr<CancellationState> state, std::uint64_t id)
				: m_state{ std::move(state) }, m_id{ id } {}

			void Dispose() override
			{
				if (auto state = std::exchange(m_state, {}).lock())
				{
					state->Unregister(m_id);
				}
			}

		private:
			std::weak_ptr<CancellationState> m_state;
			std::uint64_t m_id;
		};
	}

	// The result of CancellationToken::Register. Dispose() unregisters the callback.
	using CancellationTokenRegistration = Disposable;

	// Lets an operation observe a cancellation request. Copy freely; a default-constructed token is None (never canceled).
	class CancellationToken
	{
	public:
		CancellationToken() noexcept = default;

		static CancellationToken None() noexcept { return CancellationToken{}; }

		bool IsCancellationRequested() const noexcept { return m_state && m_state->canceled; }
		bool CanBeCanceled() const noexcept { return static_cast<bool>(m_state); }

		void ThrowIfCancellationRequested() const
		{
			if (IsCancellationRequested())
			{
				throw OperationCanceledException{};
			}
		}

		// Runs callback when canceled (immediately if already canceled). Dispose the returned registration to unregister.
		CancellationTokenRegistration Register(std::function<void()> callback) const
		{
			if (!m_state)
			{
				return CancellationTokenRegistration{};
			}
			if (m_state->canceled)
			{
				callback();
				return CancellationTokenRegistration{};
			}
			const std::uint64_t id = m_state->nextId++;
			m_state->callbacks.push_back({ id, std::move(callback) });
			return CancellationTokenRegistration{ Detail::MakeShared<Detail::CancellationRegistrationDisposable>(m_state, id) };
		}

		friend bool operator==(const CancellationToken& a, const CancellationToken& b) noexcept { return a.m_state == b.m_state; }

	private:
		friend class CancellationTokenSource;

		explicit CancellationToken(std::shared_ptr<Detail::CancellationState> state) noexcept
			: m_state{ std::move(state) } {}

		std::shared_ptr<Detail::CancellationState> m_state;
	};

	// Signals cancellation to its tokens. Copies share the same source (like a C# reference).
	class CancellationTokenSource
	{
	public:
		CancellationTokenSource()
			: m_state{ Detail::MakeShared<Detail::CancellationState>() } {}

		CancellationToken Token() const noexcept { return CancellationToken{ m_state }; }

		bool IsCancellationRequested() const noexcept { return m_state->canceled; }

		// Runs every registered callback (LIFO). If callbacks throw, the first exception is rethrown after all ran.
		void Cancel() const
		{
			auto keepAlive = m_state;
			keepAlive->Cancel();
		}

		// Unregisters from linked parent tokens. Unlike Cancel(), does not run callbacks (same as .NET).
		void Dispose() const
		{
			for (const Disposable& registration : std::exchange(m_state->linkedRegistrations, {}))
			{
				registration.Dispose();
			}
		}

		// A source that is canceled when any of the given tokens is canceled (or when it is canceled itself).
		static CancellationTokenSource CreateLinkedTokenSource(std::initializer_list<CancellationToken> tokens)
		{
			CancellationTokenSource linked;
			std::weak_ptr<Detail::CancellationState> weakState = linked.m_state;
			for (const CancellationToken& token : tokens)
			{
				if (!token.CanBeCanceled())
				{
					continue;
				}
				if (token.IsCancellationRequested())
				{
					linked.Cancel();
					break;
				}
				linked.m_state->linkedRegistrations.push_back(token.Register([weakState] {
					if (auto state = weakState.lock())
					{
						state->Cancel();
					}
				}));
			}
			return linked;
		}

		static CancellationTokenSource CreateLinkedTokenSource(const CancellationToken& token1, const CancellationToken& token2)
		{
			return CreateLinkedTokenSource({ token1, token2 });
		}

		friend bool operator==(const CancellationTokenSource& a, const CancellationTokenSource& b) noexcept { return a.m_state == b.m_state; }

	private:
		std::shared_ptr<Detail::CancellationState> m_state;
	};

	// A disposable that cancels its token when disposed (R3: CancellationDisposable).
	// Put it in a DisposableBag to cancel async work together with the owner.
	class CancellationDisposable final : public IDisposable
	{
	public:
		CancellationDisposable() = default;
		explicit CancellationDisposable(CancellationTokenSource source)
			: m_source{ std::move(source) } {}

		CancellationToken Token() const noexcept { return m_source.Token(); }
		bool IsDisposed() const noexcept { return m_source.IsCancellationRequested(); }

		void Dispose() override { m_source.Cancel(); }

	private:
		CancellationTokenSource m_source;
	};

	inline Disposable Disposable::AddTo(const CancellationToken& cancellationToken) const
	{
		if (!cancellationToken.CanBeCanceled())
		{
			return *this;
		}
		Disposable self = *this;
		cancellationToken.Register([self] { self.Dispose(); });
		return *this;
	}
}
