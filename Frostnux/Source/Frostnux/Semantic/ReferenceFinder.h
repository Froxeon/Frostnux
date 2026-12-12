#pragma once

#include "UsrIndex.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Frostnux::Semantic
{
	struct ReferenceHit
	{
		std::string	path;
		uint32_t	line = 0;
		uint32_t	column = 0;
		uint32_t	offset = 0;
		uint32_t	length = 0;
		bool		declaration = false;
	};

	[[nodiscard]] std::vector<ReferenceHit> FindReferences(const UsrIndex& index, const std::vector<std::string>& files, std::u32string_view targetUsr, std::size_t limit = 2000);

	[[nodiscard]] std::u32string ApplyRename(std::u32string_view text, const std::vector<ReferenceHit>& hits, std::u32string_view newName);
}