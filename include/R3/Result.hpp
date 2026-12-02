// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <exception>
#include "R3/Exceptions.hpp"

namespace R3
{
	// How a sequence completed: success, or failure with an exception.
	// In R3, errors in OnNext do not stop the stream (OnErrorResume); only OnCompleted(Result::Failure) ends it with an error.
	class Result
	{
	public:
		// C#: Result.Success
		static const Result Success;

		static Result Failure(std::exception_ptr exception) noexcept
		{
			Result result;
			result.m_exception = std::move(exception);
			return result;
		}

		template <class Exception>
		static Result Failure(Exception exception)
		{
			return Failure(std::make_exception_ptr(std::move(exception)));
		}

		bool IsSuccess() const noexcept { return !m_exception; }
		bool IsFailure() const noexcept { return static_cast<bool>(m_exception); }

		const std::exception_ptr& Exception() const noexcept { return m_exception; }

		// Rethrows the failure exception (does nothing on success).
		void TryThrow() const
		{
			if (m_exception)
			{
				std::rethrow_exception(m_exception);
			}
		}

	private:
		std::exception_ptr m_exception;
	};

	inline const Result Result::Success{};
}
