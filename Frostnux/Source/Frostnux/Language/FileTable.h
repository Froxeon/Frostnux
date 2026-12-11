#pragma once

#include "Frostnux/Language/SourceLocation.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Frostnux::Language
{
	class FileTable
	{
	public:
		FileId Add(const std::filesystem::path& path, std::u32string text);
		FileId Find(const std::filesystem::path& path) const;

		[[nodiscard]] std::u32string_view			Text(FileId id) const;
		[[nodiscard]] const std::filesystem::path&	Path(FileId id) const;
		[[nodiscard]] std::size_t					Count() const noexcept { return m_Paths.empty() ? 0 : m_Paths.size() - 1; }

		void Clear();

	private:
		static std::string KeyOf(const std::filesystem::path& absolute);

		std::vector<std::u32string>					m_Text;
		std::vector<std::filesystem::path>			m_Paths;
		std::unordered_map<std::string, uint16_t>	m_Lookup;
	};

	[[nodiscard]] bool LoadFileText(const std::filesystem::path& path, std::u32string& out, std::string& error);
}