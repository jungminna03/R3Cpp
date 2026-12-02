// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
#include "R3/Exceptions.hpp"
#include "R3/Internal/DiagnosticsCore.hpp"

namespace R3
{
	// Work run once per frame by a FrameProvider. Return false to be removed.
	class IFrameRunnerWorkItem : public Detail::FrameWorkTag
	{
	public:
		virtual ~IFrameRunnerWorkItem() = default;
		virtual bool MoveNext(std::int64_t frameCount) = 0;
	};

	// The "game loop" for frame-based operators (EveryUpdate, TimerFrame, DelayFrame, UniTask::Yield ...).
	class FrameProvider
	{
	public:
		virtual ~FrameProvider() = default;

		virtual std::int64_t GetFrameCount() const = 0;
		virtual void Register(std::shared_ptr<IFrameRunnerWorkItem> callback) = 0;
	};

	// Default provider until you set one: every call throws NotSupportedException with a hint.
	class NotSupportedFrameProvider final : public FrameProvider
	{
	public:
		std::int64_t GetFrameCount() const override { Throw(); }
		void Register(std::shared_ptr<IFrameRunnerWorkItem>) override { Throw(); }

	private:
		[[noreturn]] static void Throw()
		{
			throw NotSupportedException{ "ObservableSystem::DefaultFrameProvider() is not set. Set it to a ManualFrameProvider driven by your game loop "
				"(or call R3::Siv3D::Setup() when using Siv3D)." };
		}
	};

	namespace Detail
	{
		inline void PublishUnhandledException(std::exception_ptr error);
	}

	// A FrameProvider that runs one frame per Advance(). Call Advance() once per game frame (R3: FakeFrameProvider).
	//   - Work registered during a frame starts on the next Advance().
	//   - A work item that throws is removed and the exception goes to the unhandled-exception handler.
	class ManualFrameProvider final : public FrameProvider
	{
	public:
		ManualFrameProvider() = default;
		explicit ManualFrameProvider(std::int64_t frameCount)
			: m_frameCount{ frameCount } {}

		std::int64_t GetFrameCount() const override { return m_frameCount; }

		void Register(std::shared_ptr<IFrameRunnerWorkItem> callback) override
		{
			if (callback)
			{
				m_items.push_back(std::move(callback));
			}
		}

		void Advance(int count = 1)
		{
			for (int i = 0; i < count; ++i)
			{
				RunLoop();
			}
		}

		std::size_t GetRegisteredCount() const
		{
			std::size_t count = 0;
			for (const auto& item : m_items)
			{
				if (item)
				{
					++count;
				}
			}
			return count;
		}

	private:
		void RunLoop()
		{
			Detail::ScopedTiming timing{ &Detail::DiagnosticsState::frames };
			const std::size_t count = m_items.size(); // items added while running wait for the next frame
			timing.SetItems(static_cast<std::int64_t>(count));
			for (std::size_t i = 0; i < count; ++i)
			{
				std::shared_ptr<IFrameRunnerWorkItem> item = m_items[i]; // copy: the vector may grow while running
				if (!item)
				{
					continue;
				}
				bool keep = false;
				try
				{
					keep = item->MoveNext(m_frameCount);
				}
				catch (...)
				{
					keep = false;
					Detail::RecordError(&Detail::DiagnosticsState::frameWorkExceptions, "frame work item threw: " + ExceptionMessage(std::current_exception()));
					Detail::PublishUnhandledException(std::current_exception());
				}
				if (!keep)
				{
					m_items[i] = nullptr;
				}
			}
			std::erase(m_items, nullptr);
			++m_frameCount;
		}

		std::int64_t m_frameCount = 0;
		std::vector<std::shared_ptr<IFrameRunnerWorkItem>> m_items;
	};

	using FakeFrameProvider = ManualFrameProvider;
}

#include "R3/ObservableSystem.hpp"
