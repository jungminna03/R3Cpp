// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <cstdio>
#include <exception>
#include <functional>
#include <memory>
#include "R3/Exceptions.hpp"
#include "R3/FrameProvider.hpp"
#include "R3/TimeProvider.hpp"

namespace R3
{
	// Global settings (R3: ObservableSystem).
	//   ObservableSystem::DefaultFrameProvider(Detail::MakeShared<ManualFrameProvider>());
	//   ObservableSystem::DefaultTimeProvider(Detail::MakeShared<ManualTimeProvider>());
	//   ObservableSystem::RegisterUnhandledExceptionHandler([](std::exception_ptr e) { ... });
	class ObservableSystem
	{
	public:
		// C#: static FrameProvider DefaultFrameProvider { get; set; }  (nullptr resets to "not set")
		static const std::shared_ptr<FrameProvider>& DefaultFrameProvider() { return FrameProviderSlot(); }
		static void DefaultFrameProvider(std::shared_ptr<FrameProvider> frameProvider)
		{
			FrameProviderSlot() = frameProvider ? std::move(frameProvider) : std::make_shared<NotSupportedFrameProvider>();
		}

		// C#: static TimeProvider DefaultTimeProvider { get; set; }  (nullptr resets to "not set")
		static const std::shared_ptr<TimeProvider>& DefaultTimeProvider() { return TimeProviderSlot(); }
		static void DefaultTimeProvider(std::shared_ptr<TimeProvider> timeProvider)
		{
			TimeProviderSlot() = timeProvider ? std::move(timeProvider) : std::make_shared<NotSupportedTimeProvider>();
		}

		// Errors nobody handled: exceptions thrown inside OnErrorResume / OnCompleted handlers, failures of Subscribe(onNext)
		// without an error handler, frame work items that threw, and faulted UniTasks that were never awaited.
		static void RegisterUnhandledExceptionHandler(std::function<void(std::exception_ptr)> handler)
		{
			Handler() = handler ? std::move(handler) : DefaultUnhandledExceptionHandler;
		}

		static const std::function<void(std::exception_ptr)>& GetUnhandledExceptionHandler()
		{
			return Handler();
		}

		static void DefaultUnhandledExceptionHandler(std::exception_ptr error)
		{
			std::fprintf(stderr, "R3 UnhandledException: %s\n", ExceptionMessage(error).c_str());
		}

	private:
		static std::shared_ptr<FrameProvider>& FrameProviderSlot()
		{
			static std::shared_ptr<FrameProvider> provider = std::make_shared<NotSupportedFrameProvider>(); // infrastructure, not counted
			return provider;
		}

		static std::shared_ptr<TimeProvider>& TimeProviderSlot()
		{
			static std::shared_ptr<TimeProvider> provider = std::make_shared<NotSupportedTimeProvider>(); // infrastructure, not counted
			return provider;
		}

		static std::function<void(std::exception_ptr)>& Handler()
		{
			static std::function<void(std::exception_ptr)> handler = DefaultUnhandledExceptionHandler;
			return handler;
		}
	};

	namespace Detail
	{
		inline void PublishUnhandledException(std::exception_ptr error)
		{
			RecordError(&DiagnosticsState::unhandledExceptions, ExceptionMessage(error));
			try
			{
				ObservableSystem::GetUnhandledExceptionHandler()(std::move(error));
			}
			catch (...)
			{
				// The handler itself must never break the caller.
			}
		}
	}
}
