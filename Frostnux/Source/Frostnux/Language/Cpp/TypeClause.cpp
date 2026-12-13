#include "fxpch.h"
#include "TypeClause.h"

#include <algorithm>

namespace Frostnux::Language::Cpp
{
	namespace
	{
		bool IsBuiltinWord(std::u32string_view s)
		{
			return s == U"void" || s == U"bool" || s == U"char" || s == U"wchar_t" || s == U"char8_t"
				|| s == U"char16_t" || s == U"char32_t" || s == U"short" || s == U"int" || s == U"long"
				|| s == U"float" || s == U"double" || s == U"signed" || s == U"unsigned";
		}

		bool IsNoiseWord(std::u32string_view s)
		{
			return s == U"static" || s == U"inline" || s == U"explicit" || s == U"constexpr" || s == U"consteval"
				|| s == U"constinit" || s == U"mutable" || s == U"typename" || s == U"friend" || s == U"virtual"
				|| s == U"register" || s == U"thread_local" || s == U"extern" || s == U"typedef"
				|| s == U"struct" || s == U"class" || s == U"union" || s == U"enum" || s == U"volatile"
				|| s == U"public" || s == U"private" || s == U"protected";
		}

		std::u32string Join(const std::vector<std::u32string>& parts, char32_t sep)
		{
			std::u32string out;

			for (const auto& p : parts)
			{
				if (!out.empty())
					out.push_back(sep);
				out.append(p);
			}

			return out;
		}
	}

	CppType ParseTypeClause(const std::vector<ExpandedToken>& tokens, std::size_t begin, std::size_t end)
	{
		CppType ty;

		std::vector<std::u32string> segs;
		std::vector<std::u32string> builtins;

		bool autoSeen = false;
		int angle = 0;

		for (std::size_t i = begin; i < end && i < tokens.size(); ++i)
		{
			const std::u32string_view s = tokens[i].text;
			const TokenKind kind = tokens[i].token.kind;

			if (kind == TokenKind::Punct)
			{
				if (s == U"<")
				{
					if (angle > 0)
						ty.args.append(s);
					++angle;
					continue;
				}

				if (s == U">")
				{
					if (angle > 1)
						ty.args.append(s);
					if (angle > 0)
						--angle;
					continue;
				}

				if (s == U">>")
				{
					const int closers = std::min(angle - 1, 2);

					for (int c = 0; c < closers; ++c)
						ty.args.push_back(U'>');

					angle -= 2;
					if (angle < 0)
						angle = 0;
					continue;
				}

				if (angle > 0)
				{
					ty.args.append(s);
					continue;
				}

				if (s == U"*")
				{
					++ty.pointers;
					continue;
				}

				if (s == U"&")
				{
					ty.isRef = true;
					continue;
				}

				if (s == U"[")
				{
					ty.isArray = true;
					continue;
				}

				if (s == U"(")
				{
					ty.isFunction = true;
					continue;
				}

				continue;
			}

			if (angle > 0)
			{
				ty.args.append(s);
				continue;
			}

			if (s == U"const")
			{
				ty.isConst = true;
				continue;
			}

			if (IsNoiseWord(s))
				continue;

			if (s == U"auto")
			{
				autoSeen = true;
				continue;
			}

			if (IsBuiltinWord(s))
			{
				builtins.emplace_back(s);
				continue;
			}

			if (kind == TokenKind::Identifier || kind == TokenKind::Keyword)
				segs.emplace_back(s);
		}

		if (!segs.empty())
		{
			ty.kind = CppTypeKind::Named;

			for (std::size_t i = 0; i < segs.size(); ++i)
			{
				if (i > 0)
					ty.name.append(U"::");
				ty.name.append(segs[i]);
			}

			return ty;
		}

		if (autoSeen)
		{
			ty.kind = CppTypeKind::Auto;
			return ty;
		}

		if (!builtins.empty())
		{
			ty.kind = CppTypeKind::Builtin;
			ty.name = Join(builtins, U' ');
			return ty;
		}

		return ty;
	}

	std::u32string_view BaseNameOf(const CppType& type) noexcept
	{
		return type.name;
	}

	bool IsBuiltinTypeName(std::u32string_view name) noexcept
	{
		std::size_t pos = 0;
		bool any = false;

		while (pos < name.size())
		{
			while (pos < name.size() && name[pos] == U' ')
				++pos;

			std::size_t start = pos;

			while (pos < name.size() && name[pos] != U' ')
				++pos;

			if (start == pos)
				break;

			if (!IsBuiltinWord(name.substr(start, pos - start)))
				return false;

			any = true;
		}

		return any;
	}

	bool SameBaseType(const CppType& a, const CppType& b) noexcept
	{
		return a.kind == b.kind && a.name == b.name && a.pointers == b.pointers;
	}

	std::u32string FormatType(const CppType& type)
	{
		std::u32string out = type.name;

		if (!type.args.empty())
		{
			out.append(U"<");
			out.append(type.args);
			out.append(U">");
		}

		for (uint8_t i = 0; i < type.pointers; ++i)
			out.append(U"*");

		if (type.isRef)
			out.append(U"&");

		return out;
	}
}