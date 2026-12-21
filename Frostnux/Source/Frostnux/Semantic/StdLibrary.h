#pragma once

#include "Frostnux/Language/Frontend.h"

#include <string_view>
#include <vector>

namespace Frostnux::Semantic
{
	inline constexpr std::u32string_view StdPath = U"<std>";
	inline constexpr std::u32string_view PyStdPath = U"<pystd>";

	[[nodiscard]] const std::vector<Language::Definition>& StdDefinitions();
	[[nodiscard]] const std::vector<Language::Definition>& PyStdDefinitions();
}