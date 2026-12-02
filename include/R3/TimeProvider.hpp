// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
#include "R3/Disposable.hpp"
#include "R3/Exceptions.hpp"

namespace R3
{
	// .NET TimeSpan. Seconds as double; any std::chrono duration converts implicitly (500ms, 1.5s, ...).
	using TimeSpan = std::chrono::duration<double>;

	// .NET Timeout.InfiniteTimeSpan: "no period" / "never".
	inline constexpr TimeSpan InfiniteTimeSpan{ -1.0 };

	// .NET ITimer: a timer created by a TimeProvider. Dispose() stops it.
	class ITimer : public IDisposable, public Detail::TimerTag
	{
	public:
		// Reschedules the timer. dueTime = first fire (InfiniteTimeSpan = stop), period = repeat (InfiniteTimeSpan = once).
		virtual bool Change(TimeSpan dueTime, TimeSpan period) = 0;
	};

	// .NET System.TimeProvider: the source of "now" and timers for time-based operators (Timer, Debounce, UniTask::Delay ...).
	// R3Cpp is single-threaded and engine-driven: use ManualTimeProvider and Advance() it from your game loop
	// (the Siv3D adapter does this for you).
	class TimeProvider
	{
	public:
		virtual ~TimeProvider() = default;

		virtual std::int64_t GetTimestamp() const = 0;
		virtual std::int64_t TimestampFrequency() const = 0;
		virtual std::shared_ptr<ITimer> CreateTimer(std::function<void()> callback, TimeSpan dueTime, TimeSpan period) = 0;

		TimeSpan GetElapsedTime(std::int64_t startingTimestamp, std::int64_t endingTimestamp) const
		{
			return TimeSpan{ static_cast<double>(endingTimestamp - startingTimestamp) / static_cast<double>(TimestampFrequency()) };
		}

		TimeSpan GetElapsedTime(std::int64_t startingTimestamp) const
		{
			return GetElapsedTime(startingTimestamp, GetTimestamp());
		}
	};

	// Default provider until you set one: every call throws NotSupportedException with a hint.
	class NotSupportedTimeProvider final : public TimeProvider
	{
	public:
		std::int64_t GetTimestamp() const override { Throw(); }
		std::int64_t TimestampFrequency() const override { Throw(); }
		std::shared_ptr<ITimer> CreateTimer(std::function<void()>, TimeSpan, TimeSpan) override { Throw(); }

	private:
		[[noreturn]] static void Throw()
		{
			throw NotSupportedException{ "ObservableSystem::DefaultTimeProvider() is not set. Set it to a ManualTimeProvider driven by your game loop "
				"(or call R3::Siv3D::Setup() when using Siv3D)." };
		}
	};

	// A TimeProvider whose clock only moves when you call Advance(delta). Timers fire inside Advance().
	// Use it from a game loop (Advance(deltaTime) every frame) and in tests (.NET FakeTimeProvider).
	class ManualTimeProvider final : public TimeProvider
	{
	public:
		static constexpr std::int64_t Frequency = 10'000'000; // .NET ticks (100ns)

		ManualTimeProvider() = default;

		std::int64_t GetTimestamp() const override { return m_now; }
		std::int64_t TimestampFrequency() const override { return Frequency; }

		TimeSpan Now() const { return TimeSpan{ static_cast<double>(m_now) / Frequency }; }

		std::shared_ptr<ITimer> CreateTimer(std::function<void()> callback, TimeSpan dueTime, TimeSpan period) override
		{
			auto timer = Detail::MakeShared<ManualTimer>(*this, std::move(callback));
			m_timers.push_back(timer);
			timer->Change(dueTime, period);
			return timer;
		}

		// Moves the clock forward and fires due timers in time order (periodic timers may fire several times).
		void Advance(TimeSpan delta)
		{
			if (delta.count() < 0)
			{
				delta = TimeSpan::zero();
			}
			const std::int64_t target = m_now + ToTicks(delta);
			Detail::ScopedTiming timing{ &Detail::DiagnosticsState::timeAdvances };
			std::int64_t fired = 0;

			while (true)
			{
				// Earliest due timer at or before the target time.
				std::shared_ptr<ManualTimer> next;
				for (const std::weak_ptr<ManualTimer>& weak : m_timers)
				{
					const auto timer = weak.lock();
					if (!timer || !timer->m_active || timer->m_dueTicks > target)
					{
						continue;
					}
					if (!next || timer->m_dueTicks < next->m_dueTicks
						|| (timer->m_dueTicks == next->m_dueTicks && timer->m_order < next->m_order))
					{
						next = timer;
					}
				}
				if (!next)
				{
					break;
				}

				m_now = (std::max)(m_now, next->m_dueTicks);
				if (next->m_periodTicks > 0)
				{
					next->m_dueTicks += next->m_periodTicks;
				}
				else
				{
					next->m_active = false;
				}
				++fired;
				next->Fire();
			}
			timing.SetItems(fired);
			m_now = target;
			Compact();
		}

		void Advance(double deltaSeconds) { Advance(TimeSpan{ deltaSeconds }); }

		std::size_t GetActiveTimerCount() const
		{
			return static_cast<std::size_t>(std::count_if(m_timers.begin(), m_timers.end(), [](const std::weak_ptr<ManualTimer>& weak) {
				const auto timer = weak.lock();
				return timer && timer->m_active;
			}));
		}

	private:
		class ManualTimer final : public ITimer
		{
		public:
			ManualTimer(ManualTimeProvider& provider, std::function<void()> callback)
				: m_provider{ &provider }, m_callback{ std::move(callback) } {}

			bool Change(TimeSpan dueTime, TimeSpan period) override
			{
				if (m_disposed)
				{
					return false;
				}
				m_order = m_provider->m_nextOrder++;
				if (dueTime.count() < 0)
				{
					m_active = false;
					return true;
				}
				m_active = true;
				m_dueTicks = m_provider->m_now + ToTicks(dueTime);
				m_periodTicks = (period.count() <= 0) ? 0 : (std::max<std::int64_t>)(1, ToTicks(period));
				return true;
			}

			void Dispose() override
			{
				m_disposed = true;
				m_active = false;
				m_callback = nullptr;
			}

			void Fire()
			{
				if (!m_callback)
				{
					return;
				}
				auto callback = m_callback; // the callback may dispose this timer
				callback();
			}

			ManualTimeProvider* m_provider;
			std::function<void()> m_callback;
			std::int64_t m_dueTicks = 0;
			std::int64_t m_periodTicks = 0;
			std::uint64_t m_order = 0;
			bool m_active = false;
			bool m_disposed = false;
		};

		static std::int64_t ToTicks(TimeSpan span)
		{
			return static_cast<std::int64_t>(std::llround(span.count() * static_cast<double>(Frequency)));
		}

		void Compact()
		{
			std::erase_if(m_timers, [](const std::weak_ptr<ManualTimer>& weak) {
				const auto timer = weak.lock();
				return !timer || timer->m_disposed;
			});
		}

		std::int64_t m_now = 0;
		std::uint64_t m_nextOrder = 0;
		std::vector<std::weak_ptr<ManualTimer>> m_timers;
	};

	using FakeTimeProvider = ManualTimeProvider;
}
