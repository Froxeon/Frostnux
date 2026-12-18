#pragma once

#include "UsrIndex.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Frostnux::Semantic
{
	enum class MemberAccessKind : uint8_t
	{
		None = 0,
		Dot,
		Arrow,
		Scope,
	};

	struct CompletionItem
	{
		std::u32string	name;
		std::u32string	detail;
		std::u32string	usr;
		Language::SymbolKind	kind = Language::SymbolKind::Unknown;
		int				depth = 0;
		int				priority = 0;
	};

	[[nodiscard]] MemberAccessKind ParseMemberAccess(std::u32string_view text, std::size_t caret, std::u32string& target, std::u32string& prefix);

	[[nodiscard]] std::vector<CompletionItem> CompleteMembers(const UsrIndex& index, std::u32string_view text, std::size_t caret, const std::string& fromFile, std::u32string_view thisScopeUsr = {}, std::size_t limit = 64);

	[[nodiscard]] std::vector<CompletionItem> CompleteSymbols(const UsrIndex& index, std::u32string_view prefix, const std::string& fromFile, std::size_t limit = 64);
}