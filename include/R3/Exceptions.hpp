// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <stdexcept>
#include <string>

namespace R3
{
	// Thrown (or set as the result) when an operation was canceled through a CancellationToken.
	// Like .NET, cancellation is not treated as an error by the default unhandled-exception handlers.
	class OperationCanceledException : public std::runtime_error
	{
	public:
		OperationCanceledException()
			: std::runtime_error{ "The operation was canceled." } {}

		explicit OperationCanceledException(const std::string& message)
			: std::runtime_error{ message } {}
	};

	// Thrown when an object (Subject, ...) is used after Dispose().
	class ObjectDisposedException : public std::logic_error
	{
	public:
		explicit ObjectDisposedException(const std::string& objectName = "")
			: std::logic_error{ "Cannot access a disposed object. " + objectName } {}
	};

	// Thrown by operators such as FirstAsync when the sequence has no matching element.
	class InvalidOperationException : public std::logic_error
	{
	public:
		explicit InvalidOperationException(const std::string& message)
			: std::logic_error{ message } {}
	};

	// Thrown when a required provider (FrameProvider / TimeProvider) is not configured.
	class NotSupportedException : public std::logic_error
	{
	public:
		explicit NotSupportedException(const std::string& message)
			: std::logic_error{ message } {}
	};

	// True when the exception_ptr holds an OperationCanceledException.
	inline bool IsOperationCanceled(const std::exception_ptr& error) noexcept
	{
		if (!error)
		{
			return false;
		}
		try
		{
			std::rethrow_exception(error);
		}
		catch (const OperationCanceledException&)
		{
			return true;
		}
		catch (...)
		{
			return false;
		}
	}

	// Human readable message of an exception_ptr (for logging).
	inline std::string ExceptionMessage(const std::exception_ptr& error)
	{
		if (!error)
		{
			return "(null exception)";
		}
		try
		{
			std::rethrow_exception(error);
		}
		catch (const std::exception& e)
		{
			return e.what();
		}
		catch (...)
		{
			return "(unknown exception)";
		}
	}
}
