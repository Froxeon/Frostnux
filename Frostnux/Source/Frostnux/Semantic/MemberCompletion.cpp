#include "fxpch.h"
#include "MemberCompletion.h"
#include "MemberResolver.h"
#include "ExpressionType.h"

#include <algorithm>

namespace Frostnux::Semantic
{
	namespace
	{
		bool IsIdentChar(char32_t c)
		{
			return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || (c >= U'0' && c <= U'9') || c == U'_';
		}

		bool StartsWith(std::u32string_view text, std::u32string_view prefix)
		{
			return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
		}

		std::size_t MatchBack(std::u32string_view text, std::size_t close, char32_t openCh, char32_t closeCh)
		{
			int depth = 0;

			for (std::size_t i = close + 1; i-- > 0;)
			{
				if (text[i] == closeCh)
				{
					++depth;
					continue;
				}

				if (text[i] == openCh)
				{
					--depth;

					if (depth == 0)
						return i;
				}
			}

			return 0;
		}
	}

	MemberAccessKind ParseMemberAccess(std::u32string_view text, std::size_t caret, std::u32string& target, std::u32string& prefix)
	{
		target.clear();
		prefix.clear();

		if (caret > text.size())
			caret = text.size();

		std::size_t p = caret;

		while (p > 0 && IsIdentChar(text[p - 1]))
			--p;

		prefix.assign(text.substr(p, caret - p));

		std::size_t q = p;

		while (q > 0 && text[q - 1] == U' ')
			--q;

		MemberAccessKind kind = MemberAccessKind::None;

		if (q >= 2 && text[q - 1] == U'>' && text[q - 2] == U'-')
		{
			kind = MemberAccessKind::Arrow;
			q -= 2;
		}
		else if (q >= 2 && text[q - 1] == U':' && text[q - 2] == U':')
		{
			kind = MemberAccessKind::Scope;
			q -= 2;
		}
		else if (q >= 1 && text[q - 1] == U'.')
		{
			kind = MemberAccessKind::Dot;
			--q;
		}
		else
		{
			return MemberAccessKind::None;
		}

		std::size_t r = q;

		while (r > 0)
		{
			const char32_t c = text[r - 1];

			if (IsIdentChar(c) || c == U':' || c == U'.' || c == U'>' || c == U'-')
			{
				--r;
				continue;
			}

			if (c == U')')
			{
				r = MatchBack(text, r - 1, U'(', U')');
				continue;
			}

			if (c == U']')
			{
				r = MatchBack(text, r - 1, U'[', U']');
				continue;
			}

			break;
		}

		std::u32string chunk(text.substr(r, q - r));

		while (!chunk.empty() && (chunk.back() == U'.' || chunk.back() == U'>' || chunk.back() == U'-' || chunk.back() == U':'))
			chunk.pop_back();

		if (chunk.empty())
			return MemberAccessKind::None;

		if (kind == MemberAccessKind::Scope)
		{
			target = std::move(chunk);
			return kind;
		}

		std::size_t cut = 0;

		for (std::size_t i = 0; i < chunk.size(); ++i)
		{
			if (chunk[i] == U'.')
				cut = i + 1;
		}

		const std::size_t arrow = chunk.rfind(U"->");

		if (arrow != std::u32string::npos && arrow + 2 > cut)
			cut = arrow + 2;

		target = chunk.substr(cut);
		return kind;
	}

	std::vector<CompletionItem> CompleteMembers(const UsrIndex& index, std::u32string_view text, std::size_t caret, const std::string& fromFile, std::u32string_view thisScopeUsr, std::size_t limit)
	{
		std::vector<CompletionItem> out;

		std::u32string target;
		std::u32string prefix;

		const MemberAccessKind kind = ParseMemberAccess(text, caret, target, prefix);

		if (kind == MemberAccessKind::None)
			return out;

		if (target.empty() && kind != MemberAccessKind::Dot && kind != MemberAccessKind::Arrow)
			return out;

		const UsrEntry* record = nullptr;

		if (target == U"this" || target == U"*this")
		{
			if (!thisScopeUsr.empty())
				record = index.BestDefinition(thisScopeUsr, std::string());
		}
		else if (kind == MemberAccessKind::Scope)
		{
			record = ResolveRecord(index, target);
		}
		else
		{
			ExprResult expr;

			if (EvalExpressionType(index, text, caret, fromFile, thisScopeUsr, expr))
			{
				if (!expr.recordUsr.empty())
					record = index.BestDefinition(expr.recordUsr, std::string());

				if (!record)
					record = ResolveRecord(index, TypeNameOf(expr.typeText));
			}

			if (!record)
			{
				const std::vector<UsrHit> hits = index.FindByName(target, fromFile, 32);

				for (const auto& h : hits)
				{
					if (!h.entry)
						continue;

					const std::u32string_view typeName = TypeNameOf(h.entry->typeText);

					if (typeName.empty())
						continue;

					record = ResolveRecord(index, typeName);

					if (record)
						break;
				}
			}

			if (!record)
				record = ResolveRecord(index, target);
		}

		if (!record)
			return out;

		std::vector<MemberRef> members;
		CollectMembers(index, record->usr, members);

		for (const auto& m : members)
		{
			if (!m.entry || m.entry->name.empty())
				continue;

			if (!prefix.empty() && !StartsWith(m.entry->name, prefix))
				continue;

			CompletionItem item;
			item.name = m.entry->name;
			item.detail = m.entry->typeText;
			item.usr = m.entry->usr;
			item.kind = m.entry->kind;
			item.depth = m.depth;
			item.priority = m.entry->path == fromFile ? 0 : 1;
			out.push_back(std::move(item));
		}

		std::stable_sort(out.begin(), out.end(),
			[](const CompletionItem& a, const CompletionItem& b)
			{
				if (a.priority != b.priority)
					return a.priority < b.priority;

				if (a.depth != b.depth)
					return a.depth < b.depth;

				return a.name < b.name;
			});

		if (out.size() > limit)
			out.resize(limit);

		return out;
	}

	std::vector<CompletionItem> CompleteSymbols(const UsrIndex& index, std::u32string_view prefix, const std::string& fromFile, std::size_t limit)
	{
		std::vector<CompletionItem> out;

		if (prefix.empty() || limit == 0)
			return out;

		const std::vector<UsrHit> hits = index.FindByPrefix(prefix, fromFile, limit * 2);
		out.reserve(hits.size());

		for (const auto& h : hits)
		{
			if (!h.entry || h.entry->name.empty())
				continue;

			bool duplicate = false;

			for (const auto& existing : out)
			{
				if (existing.name == h.entry->name)
				{
					duplicate = true;
					break;
				}
			}

			if (duplicate)
				continue;

			CompletionItem item;
			item.name = h.entry->name;
			item.detail = h.entry->typeText.empty() ? h.entry->qualifiedName : h.entry->typeText;
			item.usr = h.entry->usr;
			item.kind = h.entry->kind;
			item.depth = 0;
			item.priority = h.priority;
			out.push_back(std::move(item));
		}

		if (out.size() > limit)
			out.resize(limit);

		return out;
	}
}