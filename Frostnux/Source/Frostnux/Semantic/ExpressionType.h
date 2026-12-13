#pragma once

#include "UsrIndex.h"
#include "Frostnux/Language/Cpp/Token.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Frostnux::Semantic
{
	struct ExprResult
	{
		std::u32string	typeText;
		std::u32string	recordUsr;
		const UsrEntry*	entry = nullptr;
	};

	[[nodiscard]] std::u32string ElementTypeOf(std::u32string_view typeText);

	[[nodiscard]] bool EvalExpressionType(const UsrIndex& index, std::u32string_view text, std::size_t caret,
		const std::string& fromFile, std::u32string_view thisScopeUsr, ExprResult& out);

	[[nodiscard]] bool EvalExpressionType(const UsrIndex& index, std::u32string_view text,
		const std::vector<Language::Cpp::Token>& tokens, std::size_t caret,
		const std::string& fromFile, std::u32string_view thisScopeUsr, ExprResult& out);
}