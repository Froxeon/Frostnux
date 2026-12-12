#pragma once

#include "Frostnux/Language/Cpp/MacroTable.h"
#include "Frostnux/Language/Frontend.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Frostnux::Language::Cpp
{
	enum class CppDeclKind : uint8_t
	{
		Namespace = 1,
		Class,
		Struct,
		Union,
		Enum,
		Enumerator,
		Function,
		Method,
		Field,
		Variable,
		Alias,
	};

	struct DeclStats
	{
		std::size_t	declarations = 0;
		std::size_t	skipped = 0;
	};

	enum CppDefFlag : uint8_t
	{
		CppDefNone = 0,
		CppDefUnqualifiedScope = 1u << 0,
		CppDefHasBody = 1u << 1,
	};

	struct DeclOptions
	{
		bool indexBodies = true;
	};

	void ParseDeclarations(FileId file, const std::vector<ExpandedToken>& tokens, std::vector<Definition>& out, DeclStats* stats = nullptr, DeclOptions options = {});
}