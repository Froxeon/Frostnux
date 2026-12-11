#pragma once
#include "Frostnux/Language/Cpp/Token.h"

#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Frostnux::Semantic {

	enum class DeclKind : uint8_t
	{
		Namespace,
		Class,
		Struct,
		Union,
		Enum,
		EnumMember,
		Function,
		Method,
		Variable,
		Field,
		Parameter,
		TypeAlias,
		Macro,
		Unknown,
	};

	struct Declaration
	{
		std::string_view	name;
		std::string_view	scope;
		std::string			signature;
		std::string_view	typeText;
		int					line = 0;
		int					column = 0;
		uint32_t			nameOffset = 0;
		DeclKind			kind = DeclKind::Unknown;
	};

	struct DeclarationHit
	{
		const std::string*	file = nullptr;
		const Declaration*	decl = nullptr;
	};

	class DeclarationIndex
	{
	public:
		void IndexFile(const std::string& path, std::u32string_view source);
		void IndexFile(const std::string& path, std::u32string_view source, const std::vector<Language::Cpp::Token>& tokens);
		void RemoveFile(const std::string& path);
		void Clear();

		[[nodiscard]] std::size_t FileCount() const { return m_Files.size(); }
		[[nodiscard]] std::size_t DeclarationCount() const { return m_DeclarationCount; }

		[[nodiscard]] const std::vector<Declaration>* DeclarationsOf(const std::string& path) const;

		[[nodiscard]] std::vector<DeclarationHit> FindByName(std::string_view name, std::size_t maxResults = 32) const;
		[[nodiscard]] std::vector<DeclarationHit> FindQualified(std::string_view qualifiedName) const;

		[[nodiscard]] std::string QualifiedNameOf(const Declaration& decl) const;

	private:
		struct FileEntry
		{
			std::string					path;
			std::vector<Declaration>	decls;
		};

		void Parse(std::u32string_view source, const std::vector<Language::Cpp::Token>& tokens, std::vector<Declaration>& out);
		void IndexEntry(FileEntry& entry);
		void UnindexEntry(FileEntry& entry);

		[[nodiscard]] std::string_view Intern(std::string_view text);
		[[nodiscard]] std::string QualifiedKey(std::string_view scope, std::string_view name) const;

		std::deque<std::string>												m_Pool;
		std::unordered_map<std::string_view, std::string_view>				m_PoolLookup;

		std::unordered_map<std::string, FileEntry>							m_Files;
		std::unordered_map<std::string, std::vector<DeclarationHit>>		m_ByQualified;
		std::unordered_map<std::string_view, std::vector<DeclarationHit>>	m_ByName;
		std::size_t															m_DeclarationCount = 0;
	};

}