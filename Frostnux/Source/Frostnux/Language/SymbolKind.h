#pragma once
#include <cstdint>

namespace Frostnux::Language
{
	enum class SymbolKind : uint8_t
	{
		Unknown = 0,
		Namespace,
		Module,
		Type,
		Struct,
		Enum,
		Enumerator,
		Function,
		Method,
		Field,
		Variable,
		Alias,
	};
}