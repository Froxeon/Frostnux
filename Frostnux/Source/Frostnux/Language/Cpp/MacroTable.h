#pragma once
#include "Frostnux/Language/Cpp/Directive.h"
#include "Frostnux/Language/Cpp/Token.h"
#include "Frostnux/Language/SourceLocation.h"
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Frostnux::Language::Cpp {

	struct MacroDef
	{
		std::u32string				name;
		bool						functionLike = false;
		bool						variadic = false;
		std::vector<std::u32string>	params;
		std::u32string				ownerText;
		std::vector<Token>			body;
		FileId						file;
		uint32_t					line = 0;
	};

	struct ExpandedToken
	{
		Token				token;
		std::u32string_view	text;
		bool				locked = false;
	};

	struct PPNote
	{
		FileId			file;
		uint32_t		line = 0;
		std::u32string	message;
	};

	class MacroTable
	{
	public:
		bool Define(const Directive& d);
		bool Undef(std::u32string_view name);

		[[nodiscard]] const MacroDef* Find(std::u32string_view name) const;
		[[nodiscard]] std::size_t Count() const noexcept { return m_Lookup.size(); }

		void Expand(std::u32string_view source, const std::vector<Token>& in, std::vector<ExpandedToken>& out, std::vector<PPNote>& notes);

		void ExpandPrepared(std::vector<ExpandedToken> work, std::vector<ExpandedToken>& out, std::vector<PPNote>& notes);

		void Clear();
	private:
		[[nodiscard]] static bool IsActive(const std::vector<std::u32string_view>& active, std::u32string_view name);
		[[nodiscard]] std::vector<ExpandedToken> Materialize(const MacroDef& m) const;
		[[nodiscard]] bool CollectArgs(const std::vector<ExpandedToken>& work, std::size_t& pos, const MacroDef& m, std::vector<std::vector<ExpandedToken>>& args) const;
		void Substitute(const MacroDef& m, const std::vector<std::vector<ExpandedToken>>& args, std::vector<ExpandedToken>& out) const;
		void ExpandVector(std::vector<ExpandedToken> work, std::vector<ExpandedToken>& out, int depth, std::vector<std::u32string_view>& active, std::vector<PPNote>& notes);

		std::deque<MacroDef>						m_Defs;
		std::unordered_map<std::u32string_view, MacroDef*>	m_Lookup;
	};

}
