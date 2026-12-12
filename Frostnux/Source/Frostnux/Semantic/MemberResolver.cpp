#include "fxpch.h"
#include "MemberResolver.h"

#include <algorithm>

namespace Frostnux::Semantic
{
	namespace
	{
		bool IsIdentChar(char32_t c)
		{
			return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || (c >= U'0' && c <= U'9') || c == U'_';
		}

		std::u32string_view LastQualifier(std::u32string_view text) noexcept
		{
			const std::size_t pos = text.rfind(U"::");

			if (pos == std::u32string_view::npos)
				return text;

			return text.substr(pos + 2);
		}

		void ResolveBase(const UsrIndex& index, const UsrEntry& owner, std::u32string_view base, const UsrEntry*& out)
		{
			out = index.FindQualified(base);

			if (out)
				return;

			std::u32string_view prefix = owner.qualifiedName;

			while (true)
			{
				const std::size_t pos = prefix.rfind(U"::");

				if (pos == std::u32string_view::npos)
					break;

				prefix = prefix.substr(0, pos);

				std::u32string candidate;
				candidate.assign(prefix.begin(), prefix.end());
				candidate.append(U"::");
				candidate.append(base.begin(), base.end());

				out = index.FindQualified(candidate);

				if (out)
					return;
			}
		}

		void CollectInto(const UsrIndex& index, const UsrEntry& record, std::vector<const UsrEntry*>& out, int depth)
		{
			if (depth > 16)
				return;

			for (const auto& base : record.bases)
			{
				const UsrEntry* parent = nullptr;
				ResolveBase(index, record, base, parent);

				if (parent)
					CollectInto(index, *parent, out, depth + 1);
			}

			if (const std::vector<UsrEntry>* children = index.ChildrenOf(record.usr))
			{
				for (const auto& child : *children)
				{
					const bool seen = std::any_of(out.begin(), out.end(),
						[&](const UsrEntry* e) { return e->usr == child.usr; });

					if (!seen)
						out.push_back(&child);
				}
			}
		}
	}

	std::u32string_view StripTemplateArgs(std::u32string_view text) noexcept
	{
		const std::size_t pos = text.find(U'<');

		if (pos == std::u32string_view::npos)
			return text;

		return text.substr(0, pos);
	}

	std::u32string_view TypeNameOf(std::u32string_view typeText) noexcept
	{
		std::u32string_view text = typeText;

		while (!text.empty() && text.front() == U' ')
			text.remove_prefix(1);

		while (!text.empty() && (text.back() == U'*' || text.back() == U'&' || text.back() == U' '))
			text.remove_suffix(1);

		if (text.size() > 6 && text.substr(0, 6) == U"const ")
			text.remove_prefix(6);

		return StripTemplateArgs(text);
	}

	const UsrEntry* ResolveRecord(const UsrIndex& index, std::u32string_view qualifiedName)
	{
		if (qualifiedName.empty())
			return nullptr;

		if (const UsrEntry* direct = index.FindQualified(qualifiedName))
			return direct;

		if (const UsrEntry* tail = index.FindQualified(LastQualifier(qualifiedName)))
			return tail;

		const std::vector<UsrHit> hits = index.FindByName(LastQualifier(qualifiedName), std::string(), 16);

		for (const auto& h : hits)
		{
			if (h.entry && h.entry->isScope)
				return h.entry;
		}

		return nullptr;
	}

	void CollectMembers(const UsrIndex& index, std::u32string_view recordUsr, std::vector<const UsrEntry*>& out)
	{
		out.clear();

		const UsrEntry* record = index.BestDefinition(recordUsr, std::string());

		if (!record)
			return;

		CollectInto(index, *record, out, 0);
	}
}