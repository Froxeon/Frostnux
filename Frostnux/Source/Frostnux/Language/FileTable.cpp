#include "fxpch.h"
#include "FileTable.h"

#include <cctype>
#include <fstream>
#include <iterator>

namespace Frostnux::Language
{
	namespace
	{
		std::u32string DecodeUtf8(std::string_view in)
		{
			std::u32string out;
			out.reserve(in.size());

			std::size_t i = 0;
			if (in.size() >= 3
				&& static_cast<unsigned char>(in[0]) == 0xEF
				&& static_cast<unsigned char>(in[1]) == 0xBB
				&& static_cast<unsigned char>(in[2]) == 0xBF)
			{
				i = 3;
			}

			while (i < in.size())
			{
				const unsigned char c = static_cast<unsigned char>(in[i]);
				if (c < 0x80)
				{
					out.push_back(static_cast<char32_t>(c));
					++i;
					continue;
				}

				uint32_t cp = 0;
				std::size_t extra = 0;
				if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
				else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
				else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
				else { out.push_back(0xFFFD); ++i; continue; }

				if (i + extra >= in.size())
				{
					out.push_back(0xFFFD);
					break;
				}

				bool ok = true;
				for (std::size_t k = 1; k <= extra; ++k)
				{
					const unsigned char cc = static_cast<unsigned char>(in[i + k]);
					if ((cc & 0xC0) != 0x80)
					{
						ok = false;
						break;
					}
					cp = (cp << 6) | (cc & 0x3F);
				}

				if (!ok || cp > 0x10FFFF)
				{
					out.push_back(0xFFFD);
					++i;
					continue;
				}

				out.push_back(static_cast<char32_t>(cp));
				i += extra + 1;
			}

			return out;
		}
	}

	bool LoadFileText(const std::filesystem::path& path, std::u32string& out, std::string& error)
	{
		std::ifstream in(path, std::ios::binary);
		if (!in)
		{
			error = "open failed";
			return false;
		}

		std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		out = DecodeUtf8(bytes);
		return true;
	}

	std::string FileTable::KeyOf(const std::filesystem::path& absolute)
	{
		std::string key = absolute.generic_string();
	#ifdef FX_PLATFORM_WINDOWS
		for (char& ch : key)
			ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	#endif
		return key;
	}

	FileId FileTable::Add(const std::filesystem::path& path, std::u32string text)
	{
		std::error_code ec;
		std::filesystem::path abs = std::filesystem::weakly_canonical(path, ec);
		if (ec)
			abs = std::filesystem::absolute(path, ec);

		const std::string key = KeyOf(abs);

		if (auto it = m_Lookup.find(key); it != m_Lookup.end())
			return FileId{ it->second };

		if (m_Paths.size() >= 0xFFFF)
			return FileId{};

		if (m_Paths.empty())
		{
			m_Paths.emplace_back();
			m_Text.emplace_back();
		}

		const uint16_t id = static_cast<uint16_t>(m_Paths.size());
		m_Lookup.emplace(key, id);
		m_Paths.push_back(std::move(abs));
		m_Text.push_back(std::move(text));
		return FileId{ id };
	}

	FileId FileTable::Find(const std::filesystem::path& path) const
	{
		std::error_code ec;
		std::filesystem::path abs = std::filesystem::weakly_canonical(path, ec);
		if (ec)
			abs = std::filesystem::absolute(path, ec);

		if (auto it = m_Lookup.find(KeyOf(abs)); it != m_Lookup.end())
			return FileId{ it->second };

		return FileId{};
	}

	std::u32string_view FileTable::Text(FileId id) const
	{
		if (!id || id.value >= m_Text.size())
			return {};
		return m_Text[id.value];
	}

	const std::filesystem::path& FileTable::Path(FileId id) const
	{
		static const std::filesystem::path kEmpty;
		if (!id || id.value >= m_Paths.size())
			return kEmpty;
		return m_Paths[id.value];
	}

	void FileTable::Clear()
	{
		m_Text.clear();
		m_Paths.clear();
		m_Lookup.clear();
	}
}