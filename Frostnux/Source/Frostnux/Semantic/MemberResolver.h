#pragma once

#include "UsrIndex.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Frostnux::Semantic
{
	struct MemberRef
	{
		const UsrEntry*	entry = nullptr;
		int				depth = 0;
	};

	[[nodiscard]] const UsrEntry* ResolveRecord(const UsrIndex& index, std::u32string_view qualifiedName);

	[[nodiscard]] std::u32string_view StripTemplateArgs(std::u32string_view text) noexcept;

	[[nodiscard]] std::u32string_view TypeNameOf(std::u32string_view typeText) noexcept;

	[[nodiscard]] std::u32string EnclosingRecordUsr(const UsrIndex& index, const std::string& path, uint32_t offset);

	void CollectMembers(const UsrIndex& index, std::u32string_view recordUsr, std::vector<MemberRef>& out);
}