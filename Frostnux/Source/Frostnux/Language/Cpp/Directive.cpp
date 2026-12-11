#include "fxpch.h"
#include "Directive.h"
#include "Frostnux/Language/Cpp/Lexer.h"

namespace Frostnux::Language::Cpp
{
	namespace
	{
		std::u32string SpliceLines(std::u32string_view raw)
		{
			std::u32string out;
			out.reserve(raw.size());

			for (std::size_t i = 0; i < raw.size(); ++i)
			{
				if (raw[i] == U'\\')
				{
					std::size_t j = i + 1;
					while (j < raw.size() && (raw[j] == U' ' || raw[j] == U'\t'))
						++j;
					if (j < raw.size() && raw[j] == U'\r')
						++j;
					if (j < raw.size() && raw[j] == U'\n')
					{
						i = j;
						continue;
					}
				}

				if (raw[i] == U'\r')
					continue;
				if (raw[i] == U'\n')
					out.push_back(U' ');
				else
					out.push_back(raw[i]);
			}

			return out;
		}

		DirectiveKind KindOf(std::u32string_view name)
		{
			if (name == U"define")	return DirectiveKind::Define;
			if (name == U"undef")	return DirectiveKind::Undef;
			if (name == U"include")	return DirectiveKind::Include;
			if (name == U"if")		return DirectiveKind::If;
			if (name == U"ifdef")	return DirectiveKind::Ifdef;
			if (name == U"ifndef")	return DirectiveKind::Ifndef;
			if (name == U"elif")	return DirectiveKind::Elif;
			if (name == U"else")	return DirectiveKind::Else;
			if (name == U"endif")	return DirectiveKind::Endif;
			if (name == U"pragma")	return DirectiveKind::Pragma;
			if (name == U"error")	return DirectiveKind::Error;
			if (name == U"line")	return DirectiveKind::Line;
			return DirectiveKind::Unknown;
		}
	}

	Directive ParseDirective(std::u32string_view source, const Token& ppToken, FileId file)
	{
		Directive d;
		d.file = file;
		d.line = ppToken.line;
		d.offset = ppToken.offset;
		const std::u32string raw = SpliceLines(Lexer::TextOf(source, ppToken));

		const std::size_t hash = raw.find(U'#');
		if (hash == std::u32string::npos)
			return d;

		d.text = raw.substr(hash + 1);

		const std::vector<Token> toks = Lexer::Tokenize(d.text);

		if (toks.empty() || (toks[0].kind != TokenKind::Identifier && toks[0].kind != TokenKind::Keyword))
			return d;

		d.kind = KindOf(Lexer::TextOf(d.text, toks[0]));

		std::size_t i = 1;

		for (std::size_t k = i; k < toks.size(); ++k)
		{
			if (toks[k].kind == TokenKind::EndOfFile)
				break;
			d.args.push_back(toks[k]);
		}

		if ((d.kind == DirectiveKind::Define || d.kind == DirectiveKind::Undef
			|| d.kind == DirectiveKind::Ifdef || d.kind == DirectiveKind::Ifndef) && !d.args.empty())
			d.macroName.assign(Lexer::TextOf(d.text, d.args.front()));

		if (d.kind == DirectiveKind::Include && !d.args.empty())
		{
			const Token& first = d.args.front();
			const std::u32string_view sv = Lexer::TextOf(d.text, first);

			if (first.kind == TokenKind::String && sv.size() >= 2)
			{
				d.includeIsSystem = false;
				d.includeText.assign(sv.substr(1, sv.size() - 2));
			}
			else if (first.kind == TokenKind::Punct && sv == U"<")
			{
				d.includeIsSystem = true;
				std::u32string acc;
				for (std::size_t k = 1; k < d.args.size(); ++k)
				{
					const std::u32string_view part = Lexer::TextOf(d.text, d.args[k]);
					if (d.args[k].kind == TokenKind::Punct && part == U">")
						break;
					acc.append(part);
				}
				d.includeText = std::move(acc);
			}
		}

		return d;
	}
}