#include <fxpch.h>
#include "Frostnux/ProjectService/SymbolIndex.h"

namespace Frostnux {

	namespace
	{
		std::size_t SepAt(std::u32string_view qualified) noexcept
		{
			const std::size_t scope = qualified.rfind(U"::");
			const std::size_t member = qualified.rfind(U".");

			if (scope == std::u32string_view::npos)
				return member == std::u32string_view::npos ? std::u32string_view::npos : member + 1;

			if (member == std::u32string_view::npos)
				return scope + 2;

			return scope > member ? scope + 2 : member + 1;
		}

		std::u32string LastSegment(std::u32string_view qualified)
		{
			const std::size_t pos = SepAt(qualified);
			if (pos == std::u32string_view::npos)
				return std::u32string(qualified);
			return std::u32string(qualified.substr(pos));
		}

		std::u32string ParentQualified(std::u32string_view qualified)
		{
			const std::size_t pos = SepAt(qualified);
			if (pos == std::u32string_view::npos)
				return {};
			return std::u32string(qualified.substr(0, pos - 1));
		}
	}

	void SymbolIndex::rebuild(const std::vector<Language::Definition>& defs)
	{
		m_scopes.clear();
		m_symbols.clear();
		m_scopeSymbols.clear();
		m_symbolsByName.clear();
		m_typeNamePool.clear();
		m_typeNameLookup.clear();

		m_scopes.emplace_back();
		m_scopes[0].parent = -1;
		m_scopes[0].kind = SymbolKind::Namespace;
		m_scopeSymbols.emplace_back();

		m_scopes.reserve(64);
		m_scopeSymbols.reserve(64);

		std::unordered_map<std::u32string_view, int, U32ViewHash> usrToScope;
		usrToScope.reserve(defs.size());

		for (const auto& d : defs)
		{
			if (!d.isScope || d.usr.empty())
				continue;

			int parent = 0;
			if (!d.parentUsr.empty())
			{
				auto it = usrToScope.find(std::u32string_view(d.parentUsr));
				if (it != usrToScope.end())
					parent = it->second;
				else
					parent = ensureQualifiedScope(ParentQualified(d.qualifiedName));
			}

			const int id = ensureScope(parent, LastSegment(d.qualifiedName), d.kind, static_cast<int>(d.column));
			usrToScope.emplace(std::u32string_view(d.usr), id);
		}

		m_symbolsByName.reserve(defs.size());

		for (const auto& d : defs)
		{
			if (d.usr.empty())
				continue;

			int scopeId = 0;
			if (!d.parentUsr.empty())
			{
				auto it = usrToScope.find(std::u32string_view(d.parentUsr));
				if (it != usrToScope.end())
					scopeId = it->second;
				else
					scopeId = ensureQualifiedScope(ParentQualified(d.qualifiedName));
			}

			const std::u32string name = LastSegment(d.qualifiedName);
			registerSymbol(scopeId, name, d.kind, d.typeText, static_cast<int>(d.line), static_cast<int>(d.column));
		}

		for (int i = 0; i < static_cast<int>(m_symbols.size()); ++i)
			m_symbolsByName.emplace(std::u32string_view(m_symbols[(std::size_t)i].name), i);
	}

	int SymbolIndex::ensureScope(int parent, const std::u32string& name, SymbolKind kind, int col)
	{
		auto it = m_scopes[(std::size_t)parent].children.find(name);
		if (it != m_scopes[(std::size_t)parent].children.end())
			return it->second;

		const int id = static_cast<int>(m_scopes.size());

		Scope s;
		s.name = name;
		s.kind = kind;
		s.parent = parent;
		s.col = col;
		s.qualified = m_scopes[(std::size_t)parent].qualified.empty()
			? name
			: m_scopes[(std::size_t)parent].qualified + U"::" + name;

		m_scopes.push_back(std::move(s));
		m_scopes[(std::size_t)parent].children[name] = id;
		m_scopeSymbols.emplace_back();

		return id;
	}

	int SymbolIndex::ensureQualifiedScope(const std::u32string& qualified)
	{
		int scope = 0;
		std::u32string cur;

		for (std::size_t i = 0; i <= qualified.size(); ++i)
		{
			const bool atEnd = i == qualified.size();
			const bool atDot = !atEnd && qualified[i] == U'.';
			const bool atSep = !atEnd && qualified[i] == U':';

			if (atSep && i + 1 < qualified.size() && qualified[i + 1] == U':')
			{
				if (!cur.empty())
				{
					scope = ensureScope(scope, cur, SymbolKind::Namespace, 0);
					cur.clear();
				}
				++i;
				continue;
			}

			if (atDot)
			{
				if (!cur.empty())
				{
					scope = ensureScope(scope, cur, SymbolKind::Namespace, 0);
					cur.clear();
				}
				continue;
			}

			if (atEnd)
			{
				if (!cur.empty())
					scope = ensureScope(scope, cur, SymbolKind::Namespace, 0);
				break;
			}

			cur.push_back(qualified[i]);
		}

		return scope;
	}

	void SymbolIndex::registerSymbol(int scopeId, const std::u32string& name, SymbolKind kind, const std::u32string& typeName, int line, int col)
	{
		if (name.empty())
			return;

		auto& table = m_scopeSymbols[(std::size_t)scopeId];

		SymbolKey probe{ std::u32string_view(name), kind };
		if (table.byNameKind.find(probe) != table.byNameKind.end())
			return;

		const int typeNameId = internTypeName(typeName);

		Symbol s;
		s.name = name;
		s.typeNameId = typeNameId;
		s.kind = kind;
		s.scopeId = scopeId;
		s.line = line;
		s.col = col;

		const int idx = static_cast<int>(m_symbols.size());
		m_symbols.push_back(std::move(s));

		table.indices.push_back(idx);

		table.byNameKind.emplace(SymbolKey{ std::u32string_view(m_symbols[(std::size_t)idx].name), kind }, idx);
	}

	int SymbolIndex::internTypeName(const std::u32string& tn)
	{
		if (tn.empty())
			return -1;

		auto it = m_typeNameLookup.find(tn);
		if (it != m_typeNameLookup.end())
			return it->second;

		const int id = static_cast<int>(m_typeNamePool.size());
		m_typeNamePool.push_back(tn);
		m_typeNameLookup.emplace(std::u32string_view(m_typeNamePool.back()), id);
		return id;
	}

	int SymbolIndex::findScope(std::u32string_view qualified) const
	{
		std::u32string q(qualified);
		while (!q.empty() && q.back() == U':') q.pop_back();
		if (q.empty()) return 0;

		std::vector<std::u32string> parts;
		std::u32string cur;
		for (char32_t c : q)
		{
			if (c == U':' || c == U'.')
			{
				if (!cur.empty()) { parts.push_back(std::move(cur)); cur.clear(); }
			}
			else cur.push_back(c);
		}
		if (!cur.empty()) parts.push_back(std::move(cur));

		int s = 0;
		for (const auto& p : parts)
		{
			auto it = m_scopes[(std::size_t)s].children.find(p);
			if (it == m_scopes[(std::size_t)s].children.end()) return -1;
			s = it->second;
		}
		return s;
	}

	const Symbol* SymbolIndex::findSymbol(int scopeId, std::u32string_view name) const
	{
		while (scopeId >= 0)
		{
			if (scopeId < static_cast<int>(m_scopeSymbols.size()))
			{
				for (int idx : m_scopeSymbols[(std::size_t)scopeId].indices)
				{
					if (m_symbols[(std::size_t)idx].name == name)
						return &m_symbols[(std::size_t)idx];
				}
			}
			scopeId = m_scopes[(std::size_t)scopeId].parent;
		}
		return nullptr;
	}

	std::vector<const Symbol*> SymbolIndex::symbolsInScope(int scopeId) const
	{
		std::vector<const Symbol*> out;
		if (scopeId < 0 || scopeId >= static_cast<int>(m_scopeSymbols.size()))
			return out;

		const auto& indices = m_scopeSymbols[(std::size_t)scopeId].indices;
		out.reserve(indices.size());
		for (int idx : indices)
			out.push_back(&m_symbols[(std::size_t)idx]);
		return out;
	}

	std::vector<const Symbol*> SymbolIndex::allSymbols() const
	{
		std::vector<const Symbol*> out;
		out.reserve(m_symbols.size());
		for (const auto& s : m_symbols) out.push_back(&s);
		return out;
	}

	const Symbol* SymbolIndex::findSymbolAnywhere(std::u32string_view name) const
	{
		auto it = m_symbolsByName.find(name);
		return it == m_symbolsByName.end() ? nullptr : &m_symbols[(std::size_t)it->second];
	}

	const Symbol* SymbolIndex::findSymbolNear(std::u32string_view name, int line, int col) const
	{
		const Symbol* best = nullptr;

		for (const auto& s : m_symbols)
		{
			if (s.name != name) continue;
			if (s.line > line) continue;
			if (s.line == line && s.col > col) continue;

			if (!best || s.line > best->line || (s.line == best->line && s.col >= best->col))
				best = &s;
		}

		return best ? best : findSymbolAnywhere(name);
	}

}
