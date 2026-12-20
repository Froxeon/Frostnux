#include "fxpch.h"
#include "UsrIndex.h"

#include <algorithm>

namespace Frostnux::Semantic
{
	std::u32string LastSegment(std::u32string_view usr)
	{
		std::u32string_view tail = usr;
		const std::size_t at = usr.rfind(U'@');

		if (at != std::u32string_view::npos)
			tail = usr.substr(at + 1);

		return std::u32string(tail.begin(), tail.end());
	}

	void UsrIndex::AddFile(const std::string& path, std::vector<Language::Definition>&& defs)
	{
		RemoveFile(path);
		InsertEntries(path, defs);
	}

	void UsrIndex::AppendFile(const std::string& path, std::vector<Language::Definition>&& defs)
	{
		InsertEntries(path, defs);
	}

	void UsrIndex::InsertEntries(const std::string& path, std::vector<Language::Definition>& defs)
	{
		std::vector<std::u32string>& owned = m_Files[path];
		owned.reserve(owned.size() + defs.size());

		for (auto& d : defs)
		{
			if (d.usr.empty())
				continue;

			UsrEntry e;
			e.name = LastSegment(d.usr);
			e.usr = d.usr;
			e.parentUsr = std::move(d.parentUsr);
			e.qualifiedName = std::move(d.qualifiedName);
			e.typeText = std::move(d.typeText);
			e.bases = std::move(d.bases);
			e.path = path;
			e.line = d.line;
			e.column = d.column;
			e.offset = d.offset;
			e.kind = d.kind;
			e.flags = d.flags;
			e.isScope = d.isScope;
		e.hasBody = d.hasBody;

			owned.push_back(e.usr);

			if (m_ByQualified.find(e.qualifiedName) == m_ByQualified.end())
				m_ByQualified.emplace(e.qualifiedName, e);

			m_Children[e.parentUsr].push_back(e);
			m_ByName[e.name].push_back(e);
			m_ByUsr[e.usr].push_back(std::move(e));
			++m_Count;
		}
	}

	void UsrIndex::RemoveFile(const std::string& path)
	{
		auto it = m_Files.find(path);
		if (it == m_Files.end())
			return;

		for (const auto& usr : it->second)
		{
			auto uit = m_ByUsr.find(usr);
			if (uit == m_ByUsr.end())
				continue;

			auto& bucket = uit->second;
			const std::size_t before = bucket.size();

			std::vector<std::u32string> parents;
			std::vector<std::u32string> names;
			std::vector<std::u32string> quals;

			for (const auto& e : bucket)
			{
				if (e.path != path)
					continue;

				parents.push_back(e.parentUsr);
				names.push_back(e.name);
				quals.push_back(e.qualifiedName);
			}

			bucket.erase(std::remove_if(bucket.begin(), bucket.end(),
				[&](const UsrEntry& e) { return e.path == path; }), bucket.end());

			const std::size_t removed = before - bucket.size();

			if (removed == 0)
				continue;

			if (m_Count >= removed)
				m_Count -= removed;

			if (bucket.empty())
				m_ByUsr.erase(uit);

			for (std::size_t i = 0; i < names.size(); ++i)
			{
				auto nit = m_ByName.find(names[i]);
				if (nit != m_ByName.end())
				{
					auto& nb = nit->second;
					nb.erase(std::remove_if(nb.begin(), nb.end(),
						[&](const UsrEntry& e) { return e.path == path && e.usr == usr; }), nb.end());
					if (nb.empty())
						m_ByName.erase(nit);
				}

				auto cit = m_Children.find(parents[i]);
				if (cit != m_Children.end())
				{
					auto& cb = cit->second;
					cb.erase(std::remove_if(cb.begin(), cb.end(),
						[&](const UsrEntry& e) { return e.path == path && e.usr == usr; }), cb.end());
					if (cb.empty())
						m_Children.erase(cit);
				}

				auto qit = m_ByQualified.find(quals[i]);
				if (qit != m_ByQualified.end() && qit->second.path == path && qit->second.usr == usr)
					m_ByQualified.erase(qit);
			}
		}

		m_Files.erase(it);
	}

	void UsrIndex::Clear()
	{
		m_ByUsr.clear();
		m_ByName.clear();
		m_Children.clear();
		m_ByQualified.clear();
		m_Files.clear();
		m_Count = 0;
	}

	std::vector<UsrHit> UsrIndex::FindByName(std::u32string_view name, const std::string& fromFile, std::size_t maxResults) const
	{
		std::vector<UsrHit> out;

		auto it = m_ByName.find(std::u32string(name));
		if (it == m_ByName.end())
			return out;

		out.reserve(it->second.size());

		for (const auto& e : it->second)
			out.push_back({ &e, e.path == fromFile ? 0 : 1 });

		std::stable_sort(out.begin(), out.end(),
			[](const UsrHit& a, const UsrHit& b) { return a.priority < b.priority; });

		if (out.size() > maxResults)
			out.resize(maxResults);

		return out;
	}

	bool UsrIndex::IsFunctionLocal(const UsrEntry& e) const
	{
		if (e.kind != Language::SymbolKind::Variable || e.parentUsr.empty())
			return false;

		const auto it = m_ByUsr.find(e.parentUsr);

		if (it == m_ByUsr.end() || it->second.empty())
			return false;

		const Language::SymbolKind parent = it->second.front().kind;

		return parent == Language::SymbolKind::Function || parent == Language::SymbolKind::Method;
	}

	std::vector<UsrHit> UsrIndex::FindByPrefix(std::u32string_view prefix, const std::string& fromFile, std::size_t maxResults) const
	{
		std::vector<UsrHit> out;

		if (prefix.empty() || maxResults == 0)
			return out;

		const std::size_t cap = maxResults * 8;

		for (const auto& bucket : m_ByName)
		{
			if (bucket.first.size() < prefix.size())
				continue;

			if (std::u32string_view(bucket.first).substr(0, prefix.size()) != prefix)
				continue;

			for (const auto& e : bucket.second)
			{
				if (e.kind == Language::SymbolKind::Unknown)
					continue;

				if (e.path != fromFile && IsFunctionLocal(e))
					continue;

				out.push_back({ &e, e.path == fromFile ? 0 : 1 });
			}

			if (out.size() >= cap)
				break;
		}

		std::stable_sort(out.begin(), out.end(),
			[prefix](const UsrHit& a, const UsrHit& b)
			{
				const bool aExact = a.entry->name == prefix;
				const bool bExact = b.entry->name == prefix;

				if (aExact != bExact)
					return aExact;

				if (a.priority != b.priority)
					return a.priority < b.priority;

				if (a.entry->name.size() != b.entry->name.size())
					return a.entry->name.size() < b.entry->name.size();

				return a.entry->name < b.entry->name;
			});

		if (out.size() > maxResults)
			out.resize(maxResults);

		return out;
	}
	const UsrEntry* UsrIndex::BestDefinition(std::u32string_view usr, const std::string& preferFile) const
	{
		auto it = m_ByUsr.find(std::u32string(usr));
		if (it == m_ByUsr.end() || it->second.empty())
			return nullptr;

		const UsrEntry* firstClean = nullptr;

		for (const auto& e : it->second)
		{
			if (!preferFile.empty() && e.path == preferFile)
				return &e;

			if (!firstClean && e.flags == 0)
				firstClean = &e;
		}

		return firstClean ? firstClean : &it->second.front();
	}

	const UsrEntry* UsrIndex::FindInFile(const std::string& path, std::u32string_view name) const
	{
		auto it = m_Files.find(path);
		if (it == m_Files.end())
			return nullptr;

		for (const auto& usr : it->second)
		{
			auto uit = m_ByUsr.find(usr);
			if (uit == m_ByUsr.end())
				continue;

			for (const auto& e : uit->second)
			{
				if (e.path == path && e.name == name)
					return &e;
			}
		}

		return nullptr;
	}

	const UsrEntry* UsrIndex::FindQualified(std::u32string_view qualifiedName) const
	{
		auto it = m_ByQualified.find(std::u32string(qualifiedName));
		if (it == m_ByQualified.end())
			return nullptr;
		return &it->second;
	}

	const std::vector<UsrEntry>* UsrIndex::ChildrenOf(std::u32string_view parentUsr) const
	{
		auto it = m_Children.find(std::u32string(parentUsr));
		if (it == m_Children.end())
			return nullptr;
		return &it->second;
	}

	void UsrIndex::CollectFileEntries(const std::string& path, std::vector<const UsrEntry*>& out) const
	{
		auto it = m_Files.find(path);

		if (it == m_Files.end())
			return;

		for (const auto& usr : it->second)
		{
			auto uit = m_ByUsr.find(usr);

			if (uit == m_ByUsr.end())
				continue;

			for (const auto& e : uit->second)
			{
				if (e.path == path)
					out.push_back(&e);
			}
		}
	}

	std::vector<std::string> UsrIndex::Files() const
	{
		std::vector<std::string> out;
		out.reserve(m_Files.size());

		for (const auto& f : m_Files)
			out.push_back(f.first);

		std::sort(out.begin(), out.end());
		return out;
	}
}
