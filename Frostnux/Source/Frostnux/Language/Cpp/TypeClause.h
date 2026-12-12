#pragma once

#include "Frostnux/Language/Cpp/MacroTable.h"
#include "Frostnux/Language/Cpp/Token.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Frostnux::Language::Cpp
{
	enum class CppTypeKind : uint8_t
	{
		Unknown = 0,
		Builtin,
		Named,
		Auto,
		Decltype,
	};

	struct CppType
	{
		CppTypeKind		kind = CppTypeKind::Unknown;
		std::u32string	name;
		std::u32string	args;
		uint8_t			pointers = 0;
		bool			isConst = false;
		bool			isRef = false;
		bool			isArray = false;
		bool			isFunction = false;
	};

	[[nodiscard]] CppType ParseTypeClause(const std::vector<ExpandedToken>& tokens, std::size_t begin, std::size_t end);

	[[nodiscard]] std::u32string_view BaseNameOf(const CppType& type) noexcept;

	[[nodiscard]] bool IsBuiltinTypeName(std::u32string_view name) noexcept;

	[[nodiscard]] bool SameBaseType(const CppType& a, const CppType& b) noexcept;

	[[nodiscard]] std::u32string FormatType(const CppType& type);
}