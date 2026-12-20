#pragma once

#include "Frostnux/Language/Frontend.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Frostnux::Semantic
{
	struct UsrEntry
	{
		std::u32string	usr;
		std::u32string	parentUsr;
		std::u32string	qualifiedName;
		std::u32string	name;
		std::u32string	typeText;
		std::vector<std::u32string> bases;
		std::string		path;
		uint32_t		line = 0;
		uint32_t		column = 0;
		uint32_t		offset = 0;
		Language::SymbolKind	kind = Language::SymbolKind::Unknown;
		uint8_t			flags = 0;
		bool			isScope = false;
		bool			hasBody = false;
	};

	struct UsrHit
	{
		const UsrEntry*	entry = nullptr;
		int				priority = 0;
	};

	class UsrIndex
	{
	public:
		void AddFile(const std::string& path, std::vector<Language::Definition>&& defs);
		void AppendFile(const std::string& path, std::vector<Language::Definition>&& defs);
		void RemoveFile(const std::string& path);
		void Clear();

		[[nodiscard]] std::size_t FileCount() const { return m_Files.size(); }
		[[nodiscard]] std::size_t DefinitionCount() const { return m_Count; }

		[[nodiscard]] std::vector<UsrHit> FindByName(std::u32string_view name, const std::string& fromFile, std::size_t maxResults) const;
		[[nodiscard]] std::vector<UsrHit> FindByPrefix(std::u32string_view prefix, const std::string& fromFile, std::size_t maxResults) const;
		[[nodiscard]] const UsrEntry* BestDefinition(std::u32string_view usr, const std::string& preferFile) const;
		[[nodiscard]] const UsrEntry* FindInFile(const std::string& path, std::u32string_view name) const;
		[[nodiscard]] const UsrEntry* FindQualified(std::u32string_view qualifiedName) const;
		[[nodiscard]] const std::vector<UsrEntry>* ChildrenOf(std::u32string_view parentUsr) const;

		void CollectFileEntries(const std::string& path, std::vector<const UsrEntry*>& out) const;
		[[nodiscard]] bool IsFunctionLocal(const UsrEntry& e) const;
		[[nodiscard]] std::vector<std::string> Files() const;

	private:
		std::unordered_map<std::u32string, std::vector<UsrEntry>>		m_ByUsr;
		std::unordered_map<std::u32string, std::vector<UsrEntry>>		m_ByName;
		std::unordered_map<std::u32string, std::vector<UsrEntry>>		m_Children;
		std::unordered_map<std::u32string, UsrEntry>					m_ByQualified;
		std::unordered_map<std::string, std::vector<std::u32string>>	m_Files;

		void InsertEntries(const std::string& path, std::vector<Language::Definition>& defs);
		std::size_t														m_Count = 0;
	};

	[[nodiscard]] std::u32string LastSegment(std::u32string_view usr);
}
