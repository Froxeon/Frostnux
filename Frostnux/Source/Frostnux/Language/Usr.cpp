#include "fxpch.h"
#include "Usr.h"

namespace Frostnux::Language
{
	char32_t UsrPrefixOf(LangId lang)
	{
		switch (lang)
		{
		case LangId::Cpp:		return U'c';
		case LangId::Python:	return U'p';
		case LangId::Java:		return U'j';
		case LangId::CSharp:	return U'k';
		default:				return U'?';
		}
	}

	std::u32string UsrRoot(LangId lang)
	{
		return std::u32string(1, UsrPrefixOf(lang));
	}

	std::u32string UsrAppend(std::u32string_view parent, char32_t sigil, std::u32string_view name)
	{
		std::u32string out(parent);

		if (!out.empty())
			out.push_back(U'@');

		out.push_back(sigil);
		out.push_back(U'@');
		out.append(name.begin(), name.end());

		return out;
	}
}