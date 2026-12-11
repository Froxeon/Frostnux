#pragma once

#include <cstdint>

namespace Frostnux::Language
{
	struct FileId
	{
		uint16_t	value = 0;

		[[nodiscard]] explicit operator bool() const noexcept { return value != 0; }
		[[nodiscard]] friend bool operator==(FileId a, FileId b) noexcept { return a.value == b.value; }
	};

	struct SourceLocation
	{
		FileId		file;
		uint32_t	offset = 0;
	};

	enum class LangId : uint8_t
	{
		Unknown,
		Cpp,
		Python,
		Java,
		CSharp,
	};
}