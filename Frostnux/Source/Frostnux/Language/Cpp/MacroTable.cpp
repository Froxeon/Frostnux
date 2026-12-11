#include "fxpch.h"
#include "MacroTable.h"
#include "Frostnux/Language/Cpp/Lexer.h"

namespace Frostnux::Language::Cpp {

	namespace {
		constexpr int kMaxDepth = 128;
		const std::u32string kComma = U",";
	}

	bool MacroTable::IsActive(const std::vector<std::u32string_view>& active, std::u32string_view name)
	{
		for (const auto& a : active)
		{
			if (a == name)
				return true;
		}
		return false;
	}

	const MacroDef* MacroTable::Find(std::u32string_view name) const
	{
		if (auto it = m_Lookup.find(name); it != m_Lookup.end())
			return it->second;
		return nullptr;
	}

	bool MacroTable::Undef(std::u32string_view name)
	{
		if (auto it = m_Lookup.find(name); it != m_Lookup.end())
		{
			m_Lookup.erase(it);
			return true;
		}
		return false;
	}

	void MacroTable::Clear()
	{
		m_Defs.clear();
		m_Lookup.clear();
	}

	bool MacroTable::Define(const Directive& d)
	{
		if (d.macroName.empty() || d.args.empty())
			return false;

		std::size_t i = 1;
		bool functionLike = false;
		bool variadic = false;
		std::vector<std::u32string> params;

		if (d.args.size() > 1 && d.args[1].kind == TokenKind::Punct && Lexer::TextOf(d.text, d.args[1]) == U"(" && d.args[1].Has(TokAdjacentToPrev))
		{
			functionLike = true;
			i = 2;

			if (i < d.args.size() && d.args[i].kind == TokenKind::Punct && Lexer::TextOf(d.text, d.args[i]) == U")")
			{
				++i;
			}
			else
			{
				for (; i < d.args.size(); ++i)
				{
					const Token& t = d.args[i];
					const std::u32string_view sv = Lexer::TextOf(d.text, t);

					if (t.kind == TokenKind::Punct && sv == U")")
					{
						++i;
						break;
					}
					if (t.kind == TokenKind::Punct && sv == U",")
						continue;
					if (t.kind == TokenKind::Punct && sv == U"...")
					{
						variadic = true;
						continue;
					}
					if (t.kind == TokenKind::Identifier)
					{
						params.emplace_back(sv);
						continue;
					}
					return false;
				}
			}
		}

		if (i > d.args.size())
			i = d.args.size();

		Undef(d.macroName);

		MacroDef m;
		m.name = d.macroName;
		m.functionLike = functionLike;
		m.variadic = variadic;
		m.params = std::move(params);
		m.ownerText = d.text;
		m.file = d.file;
		m.line = d.line;
		m.body.assign(d.args.begin() + static_cast<std::ptrdiff_t>(i), d.args.end());

		m_Defs.push_back(std::move(m));
		MacroDef& stored = m_Defs.back();
		m_Lookup.emplace(std::u32string_view(stored.name), &stored);
		return true;
	}

	std::vector<ExpandedToken> MacroTable::Materialize(const MacroDef& m) const
	{
		std::vector<ExpandedToken> out;
		out.reserve(m.body.size());

		for (const Token& t : m.body)
		{
			ExpandedToken e;
			e.token = t;
			e.token.flags |= TokFromMacroExpansion;
			e.token.fileId = m.file.value;
			e.token.line = static_cast<uint16_t>(m.line);
			e.text = Lexer::TextOf(m.ownerText, t);
			out.push_back(e);
		}
		return out;
	}

	bool MacroTable::CollectArgs(const std::vector<ExpandedToken>& work, std::size_t& pos, const MacroDef& m, std::vector<std::vector<ExpandedToken>>& args) const
	{
		std::vector<ExpandedToken> cur;
		int nest = 0;

		for (std::size_t k = pos; k < work.size(); ++k)
		{
			const ExpandedToken& t = work[k];
			const bool punct = (t.token.kind == TokenKind::Punct);

			if (punct && t.text == U"(")
			{
				++nest;
				cur.push_back(t);
			}
			else if (punct && t.text == U")")
			{
				if (nest == 0)
				{
					args.push_back(std::move(cur));
					pos = k + 1;

					if (args.size() == 1 && args[0].empty() && m.params.empty() && !m.variadic)
						args.clear();

					return true;
				}
				--nest;
				cur.push_back(t);
			}
			else if (punct && t.text == U"," && nest == 0)
			{
				args.push_back(std::move(cur));
				cur.clear();
			}
			else
			{
				cur.push_back(t);
			}
		}

		return false;
	}

	void MacroTable::Substitute(const MacroDef& m, const std::vector<std::vector<ExpandedToken>>& args, std::vector<ExpandedToken>& out) const
	{
		for (const Token& bt : m.body)
		{
			const std::u32string_view sv = Lexer::TextOf(m.ownerText, bt);

			if (bt.kind == TokenKind::Identifier)
			{
				bool replaced = false;

				for (std::size_t p = 0; p < m.params.size(); ++p)
				{
					if (m.params[p] == sv)
					{
						if (p < args.size())
							out.insert(out.end(), args[p].begin(), args[p].end());
						replaced = true;
						break;
					}
				}

				if (replaced)
					continue;

				if (m.variadic && sv == U"__VA_ARGS__")
				{
					for (std::size_t a = m.params.size(); a < args.size(); ++a)
					{
						if (a > m.params.size())
						{
							ExpandedToken c;
							c.token.kind = TokenKind::Punct;
							c.token.flags = TokFromMacroExpansion;
							c.token.fileId = m.file.value;
							c.token.line = static_cast<uint16_t>(m.line);
							c.text = kComma;
							out.push_back(c);
						}
						out.insert(out.end(), args[a].begin(), args[a].end());
					}
					continue;
				}
			}

			ExpandedToken e;
			e.token = bt;
			e.token.flags |= TokFromMacroExpansion;
			e.token.fileId = m.file.value;
			e.token.line = static_cast<uint16_t>(m.line);
			e.text = sv;
			out.push_back(e);
		}
	}

	void MacroTable::ExpandVector(std::vector<ExpandedToken> work, std::vector<ExpandedToken>& out, int depth, std::vector<std::u32string_view>& active, std::vector<PPNote>& notes)
	{
		std::size_t i = 0;

		while (i < work.size())
		{
			const ExpandedToken t = work[i];

			if (t.locked || t.token.kind != TokenKind::Identifier || IsActive(active, t.text))
			{
				ExpandedToken kept = t;
				kept.locked = t.locked || IsActive(active, t.text);
				out.push_back(kept);
				++i;
				continue;
			}

			const MacroDef* m = Find(t.text);
			if (!m)
			{
				out.push_back(t);
				++i;
				continue;
			}

			if (depth >= kMaxDepth)
			{
				PPNote n;
				n.file = t.token.fileId ? FileId{ t.token.fileId } : FileId{};
				n.line = t.token.line;
				n.message = U"macro expansion depth limit";
				notes.push_back(std::move(n));

				ExpandedToken kept = t;
				kept.locked = true;
				out.push_back(kept);
				++i;
				continue;
			}

			std::size_t consumed = 1;
			std::vector<ExpandedToken> repl;

			if (!m->functionLike)
			{
				repl = Materialize(*m);
			}
			else
			{
				if (i + 1 >= work.size())
				{
					out.push_back(t);
					++i;
					continue;
				}

				const ExpandedToken& next = work[i + 1];
				if (next.token.kind != TokenKind::Punct || next.text != U"(")
				{
					out.push_back(t);
					++i;
					continue;
				}

				std::vector<std::vector<ExpandedToken>> args;
				std::size_t pos = i + 2;

				if (!CollectArgs(work, pos, *m, args))
				{
					out.push_back(t);
					++i;
					continue;
				}

				consumed = pos - i;
				Substitute(*m, args, repl);
			}

			active.push_back(m->name);
			std::vector<ExpandedToken> part;
			ExpandVector(repl, part, depth + 1, active, notes);
			active.pop_back();

			work.erase(work.begin() + static_cast<std::ptrdiff_t>(i), work.begin() + static_cast<std::ptrdiff_t>(i + consumed));
			work.insert(work.begin() + static_cast<std::ptrdiff_t>(i), part.begin(), part.end());
		}
	}

	void MacroTable::Expand(std::u32string_view source, const std::vector<Token>& in, std::vector<ExpandedToken>& out, std::vector<PPNote>& notes)
	{
		std::vector<ExpandedToken> work;
		work.reserve(in.size());

		for (const Token& t : in)
		{
			if (t.kind == TokenKind::Comment || t.kind == TokenKind::Preprocessor)
				continue;

			ExpandedToken e;
			e.token = t;
			e.text = Lexer::TextOf(source, t);
			work.push_back(e);
		}

		std::vector<std::u32string_view> active;
		ExpandVector(std::move(work), out, 0, active, notes);
	}

	void MacroTable::ExpandPrepared(std::vector<ExpandedToken> work, std::vector<ExpandedToken>& out, std::vector<PPNote>& notes)
	{
		std::vector<std::u32string_view> active;
		ExpandVector(std::move(work), out, 0, active, notes);
	}

}
