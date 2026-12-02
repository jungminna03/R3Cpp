// R3Cpp - built-in diagnostics: counters and allocation tracking (always compiled unless R3CPP_DISABLE_DIAGNOSTICS).
// Copyright (c) 2026 jungminna03. MIT License.
//
// Cost when diagnostics are off (Release default): one bool check per allocation / OnNext / frame.
// Define R3CPP_DISABLE_DIAGNOSTICS to compile everything out (MakeShared becomes std::make_shared).
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace R3::Detail
{
	// Empty marker bases: they put R3 objects into memory categories (no size cost).
	struct ObserverTag {};
	struct ObservableTag {};
	struct SubscriptionTag {};
	struct FrameWorkTag {};
	struct TimerTag {};
	struct TaskTag {};

	enum class DiagnosticsCategory : int
	{
		Observers,     // Observer<T> (every operator step of a subscription is one)
		Observables,   // Observable sources / operators / subjects / properties
		Subscriptions, // subscriber slots inside Subject / ReactiveProperty
		FrameWork,     // work registered on a FrameProvider (EveryUpdate, DelayFrame, UniTask::Yield ...)
		Timers,        // timers created on a TimeProvider
		Tasks,         // UniTask states
		Other,         // anything else R3 allocates (cancellation states, buffers ...)
		Count,
	};

	template <class T>
	constexpr DiagnosticsCategory CategoryOf() noexcept
	{
		using U = std::remove_cv_t<T>;
		if constexpr (std::is_base_of_v<ObserverTag, U>)
		{
			return DiagnosticsCategory::Observers;
		}
		else if constexpr (std::is_base_of_v<ObservableTag, U>)
		{
			return DiagnosticsCategory::Observables;
		}
		else if constexpr (std::is_base_of_v<SubscriptionTag, U>)
		{
			return DiagnosticsCategory::Subscriptions;
		}
		else if constexpr (std::is_base_of_v<FrameWorkTag, U>)
		{
			return DiagnosticsCategory::FrameWork;
		}
		else if constexpr (std::is_base_of_v<TimerTag, U>)
		{
			return DiagnosticsCategory::Timers;
		}
		else if constexpr (std::is_base_of_v<TaskTag, U>)
		{
			return DiagnosticsCategory::Tasks;
		}
		else
		{
			return DiagnosticsCategory::Other;
		}
	}

	struct CategoryStats
	{
		std::int64_t liveCount = 0;
		std::int64_t peakCount = 0;
		std::int64_t createdCount = 0;
		std::int64_t liveBytes = 0;
		std::int64_t peakBytes = 0;
	};

	struct TimingStats
	{
		std::int64_t samples = 0;
		double totalMilliseconds = 0;
		double maxMilliseconds = 0;
		std::int64_t maxAtSample = 0;
		std::int64_t itemsTotal = 0;
		std::int64_t itemsMax = 0;

		void Add(double milliseconds, std::int64_t items)
		{
			if (milliseconds > maxMilliseconds)
			{
				maxMilliseconds = milliseconds;
				maxAtSample = samples;
			}
			++samples;
			totalMilliseconds += milliseconds;
			itemsTotal += items;
			itemsMax = (std::max)(itemsMax, items);
		}
	};

	struct DiagnosticsState
	{
		bool enabled = false;
		std::chrono::steady_clock::time_point startedAt = std::chrono::steady_clock::now();

		std::array<CategoryStats, static_cast<int>(DiagnosticsCategory::Count)> categories{};
		std::int64_t liveBytes = 0;
		std::int64_t peakBytes = 0;
		std::int64_t allocations = 0;

		std::int64_t onNextCount = 0;
		std::int64_t subscribeCount = 0;

		std::int64_t unhandledExceptions = 0;
		std::int64_t unobservedTaskExceptions = 0;
		std::int64_t frameWorkExceptions = 0;
		std::int64_t objectDisposedExceptions = 0;
		std::vector<std::string> recentErrors; // last few messages

		TimingStats frames;
		TimingStats timeAdvances;
	};

	inline DiagnosticsState& DiagnosticsData() noexcept
	{
		static DiagnosticsState state;
		return state;
	}

	inline bool DiagnosticsEnabled() noexcept
	{
#if defined(R3CPP_DISABLE_DIAGNOSTICS)
		return false;
#else
		return DiagnosticsData().enabled;
#endif
	}

	inline void RecordAllocation(DiagnosticsCategory category, std::int64_t bytes, int sign) noexcept
	{
		DiagnosticsState& state = DiagnosticsData();
		CategoryStats& stats = state.categories[static_cast<int>(category)];
		stats.liveCount += sign;
		stats.liveBytes += sign * bytes;
		state.liveBytes += sign * bytes;
		if (sign > 0)
		{
			++stats.createdCount;
			++state.allocations;
			stats.peakCount = (std::max)(stats.peakCount, stats.liveCount);
			stats.peakBytes = (std::max)(stats.peakBytes, stats.liveBytes);
			state.peakBytes = (std::max)(state.peakBytes, state.liveBytes);
		}
	}

	inline void RecordError(std::int64_t DiagnosticsState::*counter, std::string message)
	{
		if (!DiagnosticsEnabled())
		{
			return;
		}
		DiagnosticsState& state = DiagnosticsData();
		++(state.*counter);
		state.recentErrors.push_back(std::move(message));
		if (state.recentErrors.size() > 10)
		{
			state.recentErrors.erase(state.recentErrors.begin());
		}
	}

	// Allocator used by MakeShared. A small header remembers whether the block was counted, so turning diagnostics
	// on or off at runtime never makes the numbers wrong.
	template <class T, DiagnosticsCategory Category>
	class TrackingAllocator
	{
	public:
		using value_type = T;

		template <class U>
		struct rebind
		{
			using other = TrackingAllocator<U, Category>;
		};

		TrackingAllocator() noexcept = default;

		template <class U>
		TrackingAllocator(const TrackingAllocator<U, Category>&) noexcept {}

		T* allocate(std::size_t n)
		{
			const std::size_t bytes = n * sizeof(T);
			void* raw = ::operator new(bytes + HeaderSize);
			auto* header = static_cast<Header*>(raw);
			header->bytes = static_cast<std::int64_t>(bytes);
			header->tracked = DiagnosticsEnabled();
			if (header->tracked)
			{
				RecordAllocation(Category, header->bytes, +1);
			}
			return reinterpret_cast<T*>(static_cast<unsigned char*>(raw) + HeaderSize);
		}

		void deallocate(T* pointer, std::size_t) noexcept
		{
			void* raw = reinterpret_cast<unsigned char*>(pointer) - HeaderSize;
			auto* header = static_cast<Header*>(raw);
			if (header->tracked)
			{
				RecordAllocation(Category, header->bytes, -1);
			}
			::operator delete(raw);
		}

		template <class U>
		friend bool operator==(const TrackingAllocator&, const TrackingAllocator<U, Category>&) noexcept { return true; }

	private:
		struct Header
		{
			std::int64_t bytes;
			bool tracked;
		};

		static constexpr std::size_t HeaderSize = (sizeof(Header) + alignof(std::max_align_t) - 1) / alignof(std::max_align_t) * alignof(std::max_align_t);
	};

	// std::make_shared that is counted by the diagnostics (by category).
	template <class T, class... Args>
	std::shared_ptr<T> MakeShared(Args&&... args)
	{
#if defined(R3CPP_DISABLE_DIAGNOSTICS)
		return std::make_shared<T>(std::forward<Args>(args)...);
#else
		return std::allocate_shared<T>(TrackingAllocator<T, CategoryOf<T>()>{}, std::forward<Args>(args)...);
#endif
	}

	class ScopedTiming
	{
	public:
		explicit ScopedTiming(TimingStats DiagnosticsState::*stats) noexcept
			: m_stats{ stats }, m_enabled{ DiagnosticsEnabled() }
		{
			if (m_enabled)
			{
				m_start = std::chrono::steady_clock::now();
			}
		}

		void SetItems(std::int64_t items) noexcept { m_items = items; }

		~ScopedTiming()
		{
			if (m_enabled && DiagnosticsEnabled())
			{
				const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count();
				(DiagnosticsData().*m_stats).Add(ms, m_items);
			}
		}

	private:
		TimingStats DiagnosticsState::*m_stats;
		bool m_enabled;
		std::int64_t m_items = 0;
		std::chrono::steady_clock::time_point m_start{};
	};
}
