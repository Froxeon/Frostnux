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

		std::vector<std::u32string>& owned = m_Files[path];
		owned.reserve(defs.size());

		for (auto& d : defs)
		{
			if (d.usr.empty())
				continue;

			UsrEntry e;
			e.name = LastSegment(d.usr);
			e.usr = std::move(d.usr);
			e.path = path;
			e.line = d.line;
			e.column = d.column;
			e.offset = d.offset;
			e.kind = d.kind;
			e.flags = d.flags;

			owned.push_back(e.usr);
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
			const std::u32string name = LastSegment(usr);

			const std::size_t before = bucket.size();
			bucket.erase(std::remove_if(bucket.begin(), bucket.end(),
				[&](const UsrEntry& e) { return e.path == path; }), bucket.end());

			const std::size_t removed = before - bucket.size();
			if (removed == 0)
				continue;

			if (m_Count >= removed)
				m_Count -= removed;

			if (bucket.empty())
				m_ByUsr.erase(uit);

			auto nit = m_ByName.find(name);
			if (nit != m_ByName.end())
			{
				auto& nb = nit->second;
				nb.erase(std::remove_if(nb.begin(), nb.end(),
					[&](const UsrEntry& e) { return e.path == path; }), nb.end());
				if (nb.empty())
					m_ByName.erase(nit);
			}
		}

		m_Files.erase(it);
	}

	void UsrIndex::Clear()
	{
		m_ByUsr.clear();
		m_ByName.clear();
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
}