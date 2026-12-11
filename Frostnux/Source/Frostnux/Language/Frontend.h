#pragma once

#include "Frostnux/Language/SourceLocation.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Frostnux::Language
{
	struct Definition
	{
		std::u32string	qualifiedName;
		std::u32string	signature;
		SourceLocation	location;
		uint8_t			kind = 0;		// 由各前端自己解释，UI 只用来挑图标
	};

	class IFrontend
	{
	public:
		virtual ~IFrontend() = default;

		[[nodiscard]] virtual LangId Id() const = 0;

		virtual void IndexFile(FileId file, std::vector<Definition>& out) = 0;

		virtual bool GotoDefinition(FileId file, uint32_t offset, Definition& out) = 0;

		virtual void Complete(FileId file, uint32_t offset, std::vector<Definition>& out) = 0;
	};

	// 由 ProjectIndex 在扫描时调用，把扩展名映射到前端
	[[nodiscard]] LangId LanguageOfPath(std::string_view extension) noexcept;
}