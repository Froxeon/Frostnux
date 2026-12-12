#pragma once

#include "UsrIndex.h"

#include <string_view>
#include <vector>

namespace Frostnux::Semantic
{
	[[nodiscard]] const UsrEntry* ResolveRecord(const UsrIndex& index, std::u32string_view qualifiedName);

	[[nodiscard]] std::u32string_view StripTemplateArgs(std::u32string_view text) noexcept;

	[[nodiscard]] std::u32string_view TypeNameOf(std::u32string_view typeText) noexcept;

	void CollectMembers(const UsrIndex& index, std::u32string_view recordUsr, std::vector<const UsrEntry*>& out);
}