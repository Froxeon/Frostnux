#pragma once

#include "Frostnux/Language/Cpp/Directive.h"
#include "Frostnux/Language/Cpp/MacroTable.h"

#include <cstdint>
#include <vector>

namespace Frostnux::Language::Cpp
{
	struct EvalResult
	{
		bool	value = false;
		bool	ok = true;
	};

	[[nodiscard]] EvalResult EvaluateCondition(const Directive& d, MacroTable& macros, std::vector<PPNote>& notes);
}