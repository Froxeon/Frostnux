#include "fxpch.h"
#include "MemberResolver.h"
#include "Frostnux/Language/Cpp/DeclarationParser.h"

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

		int EntryRank(const UsrEntry& e) noexcept
		{
			if ((e.flags & Language::Cpp::CppDefHasBody) != 0)
				return 1;

			return 0;
		}

		bool PreferEntry(const UsrEntry& next, const UsrEntry& kept) noexcept
		{
			const int nextRank = EntryRank(next);
			const int keptRank = EntryRank(kept);

			if (nextRank != keptRank)
				return nextRank < keptRank;

			if (next.path != kept.path)
				return next.path < kept.path;

			return next.offset < kept.offset;
		}

		void CollectInto(const UsrIndex& index, const UsrEntry& record, std::vector<MemberRef>& out, int depth)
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
				const std::size_t first = out.size();

				for (const auto& child : *children)
				{
					if (child.usr.empty())
						continue;

					bool merged = false;

					for (std::size_t i = 0; i < out.size(); ++i)
					{
						if (!out[i].entry || out[i].entry->usr != child.usr)
							continue;

						if (i >= first && PreferEntry(child, *out[i].entry))
							out[i].entry = &child;

						merged = true;
						break;
					}

					if (!merged)
						out.push_back({ &child, depth });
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

	std::u32string EnclosingRecordUsr(const UsrIndex& index, const std::string& path, uint32_t offset)
	{
		std::vector<const UsrEntry*> entries;
		index.CollectFileEntries(path, entries);

		const UsrEntry* best = nullptr;

		for (const auto* e : entries)
		{
			if (!e || e->parentUsr.empty() || e->offset > offset)
				continue;

			if (e->usr.find(U"@F@") == std::u32string::npos)
				continue;

			const UsrEntry* owner = index.BestDefinition(e->parentUsr, std::string());

			if (!owner || !owner->isScope)
				continue;

			if (!best || e->offset >= best->offset)
				best = e;
		}

		if (!best)
			return std::u32string();

		const UsrEntry* owner = index.BestDefinition(best->parentUsr, std::string());

		if (!owner)
			return std::u32string();

		return owner->usr;
	}

	void CollectMembers(const UsrIndex& index, std::u32string_view recordUsr, std::vector<MemberRef>& out)
	{
		out.clear();

		const UsrEntry* record = index.BestDefinition(recordUsr, std::string());

		if (!record)
			return;

		CollectInto(index, *record, out, 0);
	}
}