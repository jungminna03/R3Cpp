#pragma once

#include <doctest/doctest.h>
#include <R3.hpp>
#include <string>
#include <vector>

// Installs fresh Manual frame/time providers as ObservableSystem defaults for one test.
struct ProviderScope
{
	std::shared_ptr<R3::ManualFrameProvider> frame = std::make_shared<R3::ManualFrameProvider>();
	std::shared_ptr<R3::ManualTimeProvider> time = std::make_shared<R3::ManualTimeProvider>();

	ProviderScope()
	{
		R3::ObservableSystem::DefaultFrameProvider(frame);
		R3::ObservableSystem::DefaultTimeProvider(time);
	}

	~ProviderScope()
	{
		R3::ObservableSystem::DefaultFrameProvider(nullptr);
		R3::ObservableSystem::DefaultTimeProvider(nullptr);
	}
};

// Captures unhandled exceptions for one test.
struct UnhandledCapture
{
	std::vector<std::string> messages;

	UnhandledCapture()
	{
		R3::ObservableSystem::RegisterUnhandledExceptionHandler([this](std::exception_ptr e) { messages.push_back(R3::ExceptionMessage(e)); });
	}

	~UnhandledCapture()
	{
		R3::ObservableSystem::RegisterUnhandledExceptionHandler(nullptr);
	}
};
