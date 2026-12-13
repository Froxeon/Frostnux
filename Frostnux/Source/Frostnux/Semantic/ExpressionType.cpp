#include "fxpch.h"
#include "ExpressionType.h"
#include "MemberResolver.h"
#include "Frostnux/Language/Cpp/Lexer.h"
#include "Frostnux/Language/Cpp/DeclarationParser.h"

#include <algorithm>

namespace Frostnux::Semantic
{
	namespace
	{
		using Language::Cpp::Lexer;
		using Language::Cpp::Token;
		using Language::Cpp::TokenKind;
		using Language::Cpp::CppDeclKind;

		struct Tk
		{
			TokenKind		kind = TokenKind::EndOfFile;
			std::u32string	text;
			uint32_t		offset = 0;
		};

		bool IsPunct(const Tk& t, std::u32string_view s)
		{
			return t.kind == TokenKind::Punct && t.text == s;
		}

		bool IsIdent(const Tk& t)
		{
			return t.kind == TokenKind::Identifier;
		}

		bool IsSelf(const Tk& t)
		{
			return t.kind == TokenKind::Keyword && t.text == U"this";
		}

		bool IsName(const Tk& t)
		{
			return IsIdent(t) || IsSelf(t);
		}

		std::u32string_view Trim(std::u32string_view t)
		{
			while (!t.empty() && (t.front() == U' ' || t.front() == U'\t'))
				t.remove_prefix(1);

			while (!t.empty() && (t.back() == U' ' || t.back() == U'\t'))
				t.remove_suffix(1);

			return t;
		}

		bool IsContainerOfElements(std::u32string_view head)
		{
			return head == U"vector" || head == U"array" || head == U"deque" || head == U"list"
				|| head == U"set" || head == U"unordered_set" || head == U"multiset"
				|| head == U"optional" || head == U"unique_ptr" || head == U"shared_ptr"
				|| head == U"weak_ptr";
		}

		bool IsContainerOfPairs(std::u32string_view head)
		{
			return head == U"map" || head == U"unordered_map" || head == U"multimap"
				|| head == U"unordered_multimap" || head == U"pair";
		}

		std::u32string_view TemplateHead(std::u32string_view text)
		{
			const std::size_t pos = text.rfind(U"::");

			if (pos == std::u32string_view::npos)
				return text;

			return text.substr(pos + 2);
		}

		bool SplitTemplateArgs(std::u32string_view typeText, std::u32string_view& head, std::u32string_view& first, std::u32string_view& second)
		{
			const std::size_t open = typeText.find(U'<');

			if (open == std::u32string_view::npos)
				return false;

			int depth = 0;
			std::size_t close = std::u32string_view::npos;
			std::size_t split = std::u32string_view::npos;

			for (std::size_t i = open; i < typeText.size(); ++i)
			{
				const char32_t c = typeText[i];

				if (c == U'<')
				{
					++depth;
					continue;
				}

				if (c == U'>')
				{
					--depth;

					if (depth == 0)
					{
						close = i;
						break;
					}

					continue;
				}

				if (c == U',' && depth == 1 && split == std::u32string_view::npos)
					split = i;
			}

			if (close == std::u32string_view::npos)
				return false;

			head = Trim(typeText.substr(0, open));

			if (split == std::u32string_view::npos)
			{
				first = Trim(typeText.substr(open + 1, close - open - 1));
				second = {};
			}
			else
			{
				first = Trim(typeText.substr(open + 1, split - open - 1));
				second = Trim(typeText.substr(split + 1, close - split - 1));
			}

			return true;
		}

		std::size_t MatchForward(const std::vector<Tk>& tokens, std::size_t open, std::u32string_view o, std::u32string_view c)
		{
			int depth = 0;

			for (std::size_t i = open; i < tokens.size(); ++i)
			{
				if (IsPunct(tokens[i], o))
				{
					++depth;
					continue;
				}

				if (IsPunct(tokens[i], c))
				{
					--depth;

					if (depth == 0)
						return i;
				}
			}

			return tokens.size();
		}

		const UsrEntry* FindBaseEntry(const UsrIndex& index, std::u32string_view name, const std::string& fromFile, uint32_t limit)
		{
			const std::vector<UsrHit> hits = index.FindByName(name, fromFile, 64);

			const UsrEntry* nearest = nullptr;

			for (const auto& h : hits)
			{
				if (!h.entry || h.entry->typeText.empty())
					continue;

				if (h.entry->path != fromFile || h.entry->offset > limit)
					continue;

				if (!nearest || h.entry->offset >= nearest->offset)
					nearest = h.entry;
			}

			if (nearest)
				return nearest;

			for (const auto& h : hits)
			{
				if (h.entry && !h.entry->typeText.empty())
					return h.entry;
			}

			return nullptr;
		}

		const UsrEntry* MemberOf(const UsrIndex& index, const UsrEntry& record, std::u32string_view name)
		{
			std::vector<MemberRef> members;
			CollectMembers(index, record.usr, members);

			const UsrEntry* best = nullptr;

			for (const auto& m : members)
			{
				if (!m.entry || m.entry->name != name)
					continue;

				if (!best)
					best = m.entry;
			}

			return best;
		}

		bool ReturnTypeOf(const UsrEntry& entry, std::u32string& out)
		{
			const auto kind = static_cast<CppDeclKind>(entry.kind);

			if (kind != CppDeclKind::Function && kind != CppDeclKind::Method)
				return false;

			const std::u32string_view text = Trim(entry.typeText);

			if (text.empty() || text.front() == U'(')
				return false;

			out.assign(text.begin(), text.end());
			return true;
		}
	}

	std::u32string ElementTypeOf(std::u32string_view typeText)
	{
		std::u32string_view text = Trim(typeText);

		while (!text.empty() && (text.back() == U'*' || text.back() == U'&'))
			text = Trim(text.substr(0, text.size() - 1));

		if (!text.empty() && text.back() == U']')
		{
			const std::size_t open = text.rfind(U'[');

			if (open != std::u32string_view::npos)
				return ElementTypeOf(text.substr(0, open));
		}

		std::u32string_view head;
		std::u32string_view first;
		std::u32string_view second;

		if (!SplitTemplateArgs(text, head, first, second))
			return {};

		const std::u32string_view tail = TemplateHead(head);

		if (IsContainerOfElements(tail))
			return std::u32string(first.begin(), first.end());

		if (tail == U"pair")
			return std::u32string(first.begin(), first.end());

		if (IsContainerOfPairs(tail))
		{
			if (!second.empty())
				return std::u32string(second.begin(), second.end());
		}

		return {};
	}

	namespace
	{
		bool EvalTokens(const UsrIndex& index, std::u32string_view text, const std::vector<Token>& raw,
			std::size_t caret, const std::string& fromFile, std::u32string_view thisScopeUsr, ExprResult& out)
		{
			out = {};

			if (caret > text.size())
				caret = text.size();

			std::vector<Tk> tokens;
			tokens.reserve(raw.size());

			for (const auto& token : raw)
			{
				if (token.kind == TokenKind::Comment || token.kind == TokenKind::Preprocessor)
					continue;

				if (token.offset >= caret)
					continue;

				Tk t;
				const std::u32string_view slice = Lexer::TextOf(text, token);
				t.text.assign(slice.begin(), slice.end());
				t.kind = token.kind;
				t.offset = token.offset;
				tokens.push_back(std::move(t));
			}

			std::size_t end = tokens.size();

			if (end == 0)
				return false;

			if (IsIdent(tokens[end - 1]))
				--end;

			if (end == 0)
				return false;

			if (IsPunct(tokens[end - 1], U".") || IsPunct(tokens[end - 1], U"->") || IsPunct(tokens[end - 1], U"::"))
				--end;

			if (end == 0)
				return false;

			std::size_t start = end;
			int depth = 0;

			for (std::size_t i = end; i-- > 0;)
			{
				const Tk& t = tokens[i];

				if (IsPunct(t, U")") || IsPunct(t, U"]") || IsPunct(t, U">"))
				{
					++depth;
					start = i;
					continue;
				}

				if (IsPunct(t, U"(") || IsPunct(t, U"[") || IsPunct(t, U"<"))
				{
					if (depth > 0)
					{
						--depth;
						start = i;
						continue;
					}

					break;
				}

				if (depth > 0)
				{
					start = i;
					continue;
				}

				if (IsName(t) || IsPunct(t, U".") || IsPunct(t, U"->") || IsPunct(t, U"::") || IsPunct(t, U","))
				{
					start = i;
					continue;
				}

				break;
			}

			if (start >= end)
				return false;

			std::u32string qualified;

			if (IsName(tokens[start]) && tokens[start].text == U"this")
			{
				if (thisScopeUsr.empty())
					return false;

				const UsrEntry* record = index.BestDefinition(thisScopeUsr, std::string());

				if (!record)
					return false;

				out.recordUsr = record->usr;
				out.typeText = record->qualifiedName;
			}
			else if (IsIdent(tokens[start]))
			{
				const UsrEntry* base = FindBaseEntry(index, tokens[start].text, fromFile, static_cast<uint32_t>(caret));

				if (base)
				{
					out.entry = base;
					out.typeText = base->typeText;
				}
				else
				{
					qualified = tokens[start].text;

					if (const UsrEntry* record = index.FindQualified(qualified))
						out.recordUsr = record->usr;
				}
			}
			else
			{
				return false;
			}

			std::size_t i = start + 1;

			while (i < end)
			{
				const Tk& t = tokens[i];

				if (IsPunct(t, U"::"))
				{
					if (i + 1 >= end || !IsIdent(tokens[i + 1]))
						return false;

					if (qualified.empty())
						qualified = out.typeText;

					if (qualified.empty())
						return false;

					qualified.append(U"::");
					qualified.append(tokens[i + 1].text);

					const UsrEntry* target = index.FindQualified(qualified);

					out.entry = target;
					out.recordUsr = target ? target->usr : std::u32string();
					out.typeText = qualified;

					i += 2;
					continue;
				}

				if (IsPunct(t, U".") || IsPunct(t, U"->"))
				{
					if (i + 1 >= end || !IsIdent(tokens[i + 1]))
						return false;

					const UsrEntry* record = nullptr;

					if (!out.recordUsr.empty())
						record = index.BestDefinition(out.recordUsr, std::string());

					if (!record)
						record = ResolveRecord(index, TypeNameOf(out.typeText));

					if (!record)
						return false;

					const UsrEntry* member = MemberOf(index, *record, tokens[i + 1].text);

					if (!member)
						return false;

					out.entry = member;
					out.typeText = member->typeText;
					out.recordUsr = member->isScope ? member->usr : std::u32string();

					i += 2;
					continue;
				}

				if (IsPunct(t, U"("))
				{
					std::u32string ret;

					if (!out.entry || !ReturnTypeOf(*out.entry, ret))
						return false;

					out.typeText = std::move(ret);
					out.recordUsr.clear();
					out.entry = nullptr;
					i = MatchForward(tokens, i, U"(", U")") + 1;
					continue;
				}

				if (IsPunct(t, U"["))
				{
					const std::u32string element = ElementTypeOf(out.typeText);

					if (element.empty())
						return false;

					out.typeText = element;
					out.recordUsr.clear();
					out.entry = nullptr;
					i = MatchForward(tokens, i, U"[", U"]") + 1;
					continue;
				}

				break;
			}

			return !out.typeText.empty() || !out.recordUsr.empty();
		}
	}

	bool EvalExpressionType(const UsrIndex& index, std::u32string_view text, std::size_t caret,
		const std::string& fromFile, std::u32string_view thisScopeUsr, ExprResult& out)
	{
		return EvalTokens(index, text, Lexer::Tokenize(text), caret, fromFile, thisScopeUsr, out);
	}

	bool EvalExpressionType(const UsrIndex& index, std::u32string_view text, const std::vector<Token>& tokens,
		std::size_t caret, const std::string& fromFile, std::u32string_view thisScopeUsr, ExprResult& out)
	{
		return EvalTokens(index, text, tokens, caret, fromFile, thisScopeUsr, out);
	}
}
