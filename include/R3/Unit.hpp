// R3Cpp - C++ port of Cysharp/R3 (https://github.com/Cysharp/R3)
// Copyright (c) 2024 Cysharp, Inc. / Copyright (c) 2026 jungminna03. MIT License.
#pragma once

#include <cstddef>
#include <functional>

namespace R3
{
	// A type with a single value. Used as the "event without payload" type: Observable<Unit>.
	struct Unit
	{
		static const Unit Default;

		friend constexpr bool operator==(Unit, Unit) noexcept { return true; }
	};

	inline constexpr Unit Unit::Default{};
}

template <>
struct std::hash<R3::Unit>
{
	std::size_t operator()(R3::Unit) const noexcept { return 0; }
};
