#include "fxpch.h"
#include "SymbolIndex.h"

namespace Frostnux {

	namespace {

		[[nodiscard]] bool isIdentStart(char32_t c)
		{
			return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_' || c > 127;
		}
		[[nodiscard]] bool isIdentChar(char32_t c)
		{
			return isIdentStart(c) || (c >= U'0' && c <= U'9');
		}

		void tokenizeLine(std::u32string_view line, std::vector<SymbolToken>& out)
		{
			out.clear();
			const int n = (int)line.size();
			int i = 0;
			while (i < n)
			{
				char32_t c = line[i];
				if (c == U' ' || c == U'\t' || c == U'\r') { ++i; continue; }

				if (c == U'/' && i + 1 < n && line[(size_t)i + 1] == U'/') break;

				if (c == U'/' && i + 1 < n && line[(size_t)i + 1] == U'*')
				{
					i += 2;
					while (i + 1 < n && !(line[i] == U'*' && line[(size_t)i + 1] == U'/')) ++i;
					i = (i + 1 < n) ? i + 2 : n;
					continue;
				}

				if (c == U'"' || c == U'\'')
				{
					char32_t q = c;
					int s = i++;
					while (i < n)
					{
						if (line[i] == U'\\' && i + 1 < n) { i += 2; continue; }
						if (line[i] == q) { ++i; break; }
						++i;
					}
					out.push_back(SymbolToken(SymbolToken::Kind::String, line.substr(static_cast<std::size_t>(s), static_cast<std::size_t>(i - s)), s));
					continue;
				}

				if (isIdentStart(c))
				{
					int s = i;
					while (i < n && isIdentChar(line[i])) ++i;
					out.push_back(SymbolToken(SymbolToken::Kind::Ident, line.substr(static_cast<std::size_t>(s), static_cast<std::size_t>(i - s)), s));
					continue;
				}

				if (c >= U'0' && c <= U'9')
				{
					int s = i;
					while (i < n && (isIdentChar(line[i]) || line[i] == U'.')) ++i;
					out.push_back(SymbolToken(SymbolToken::Kind::Number, line.substr(static_cast<std::size_t>(s), static_cast<std::size_t>(i - s)), s));
					continue;
				}

				out.push_back(SymbolToken(SymbolToken::Kind::Punct, line.substr(static_cast<std::size_t>(i), 1), i));
				++i;
			}
		}

		[[nodiscard]] bool isTypeModifier(std::u32string_view w)
		{
			if (w.empty()) return false;
			switch (w[0])
			{
			case U'c': return w == U"const" || w == U"volatile" || w == U"constexpr" || w == U"consteval" || w == U"constinit";
			case U's': return w == U"static";
			case U'e': return w == U"extern" || w == U"explicit";
			case U'i': return w == U"inline";
			case U'v': return w == U"virtual" || w == U"volatile";
			case U'f': return w == U"friend";
			case U'm': return w == U"mutable";
			case U'r': return w == U"register";
			case U't': return w == U"thread_local" || w == U"typename" || w == U"typedef" || w == U"template";
			case U'u': return w == U"using";
			default:  return false;
			}
		}

		[[nodiscard]] bool isControlKeyword(std::u32string_view w)
		{
			if (w.empty()) return false;
			switch (w[0])
			{
			case U'a': return w == U"alignof";
			case U'b': return w == U"break";
			case U'c': return w == U"case" || w == U"continue" || w == U"catch";
			case U'd': return w == U"do" || w == U"default" || w == U"delete" || w == U"decltype";
			case U'e': return w == U"else";
			case U'f': return w == U"for";
			case U'g': return w == U"goto";
			case U'i': return w == U"if";
			case U'n': return w == U"new";
			case U'o': return w == U"operator";
			case U'r': return w == U"return";
			case U's': return w == U"switch" || w == U"sizeof" || w == U"static_assert";
			case U't': return w == U"try" || w == U"throw" || w == U"this";
			case U'w': return w == U"while";
			default:  return false;
			}
		}

	}

	struct SymbolIndex::ParseContext
	{
		std::vector<int>	scopeStack = { 0 };
		std::vector<bool>	braceIsScope;
		bool				pendingScope = false;
		bool				enumBody = false;
		int					enumBraceDepth = 0;
		bool				enumExpectValue = true;
	};

	void SymbolIndex::rebuild(const TextBuffer& buf)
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

		std::vector<SymbolToken> lineTokens;
		lineTokens.reserve(64);

		ParseContext ctx;

		const int n = buf.lineCount();
		for (int i = 0; i < n; ++i)
		{
			tokenizeLine(buf.line(i), lineTokens);
			if (!lineTokens.empty() || ctx.enumBody)
				processTokens(lineTokens, i, ctx);
		}

		m_symbolsByName.reserve(m_symbols.size());
		for (int i = 0; i < static_cast<int>(m_symbols.size()); ++i)
		{
			m_symbolsByName.emplace(std::u32string_view(m_symbols[i].name), i);
		}
	}

	int SymbolIndex::consumeEnumBody(const std::vector<SymbolToken>& toks, int line, ParseContext& ctx, int start)
	{
		const int n = (int)toks.size();
		int i = start;
		while (i < n)
		{
			const auto& t = toks[(size_t)i];

			if (t.kind == SymbolToken::Kind::Punct)
			{
				if (t.text == U"{")
				{
					++ctx.enumBraceDepth;
					++i;
					continue;
				}
				if (t.text == U"}")
				{
					if (ctx.enumBraceDepth > 0)
					{
						--ctx.enumBraceDepth;
						++i;
						continue;
					}
					ctx.enumBody = false;
					ctx.enumBraceDepth = 0;
					ctx.enumExpectValue = true;
					return i + 1;
				}
				if (t.text == U",")
				{
					if (ctx.enumBraceDepth == 0) ctx.enumExpectValue = true;
					++i;
					continue;
				}
				if (t.text == U"=")
				{
					if (ctx.enumBraceDepth == 0) ctx.enumExpectValue = false;
					++i;
					continue;
				}
				++i;
				continue;
			}

			if (t.kind == SymbolToken::Kind::Ident)
			{
				if (ctx.enumBraceDepth == 0 && ctx.enumExpectValue && !isTypeModifier(t.text) && !isControlKeyword(t.text))
				{
					registerSymbol(ctx, std::u32string(t.text), SymbolKind::EnumValue, {}, line, t.col);
					ctx.enumExpectValue = false;
				}
				++i;
				continue;
			}

			++i;
		}
		return -1;
	}

	void SymbolIndex::processTokens(const std::vector<SymbolToken>& toks, int line, ParseContext& ctx)
	{
		const int n = (int)toks.size();
		int i = 0;

		if (ctx.enumBody)
		{
			int next = consumeEnumBody(toks, line, ctx, 0);
			if (next < 0) return;
			i = next;
		}

		while (i < n)
		{
			const auto& t = toks[(size_t)i];

			if (t.kind == SymbolToken::Kind::Punct)
			{
				if (t.text == U"{")
				{
					ctx.braceIsScope.push_back(ctx.pendingScope);
					ctx.pendingScope = false;
					++i;
					continue;
				}
				if (t.text == U"}")
				{
					if (!ctx.braceIsScope.empty())
					{
						if (ctx.braceIsScope.back() && ctx.scopeStack.size() > 1)
							ctx.scopeStack.pop_back();
						ctx.braceIsScope.pop_back();
					}
					++i;
					continue;
				}
				++i;
				continue;
			}

			if (t.kind != SymbolToken::Kind::Ident) { ++i; continue; }
			const auto& w = t.text;

			if (w == U"namespace")
			{
				if (i + 1 < n && toks[(size_t)i + 1].kind == SymbolToken::Kind::Ident)
				{
					int braceIdx = -1;
					for (int j = i + 2; j < n; ++j)
					{
						if (toks[(size_t)j].kind != SymbolToken::Kind::Punct) continue;
						if (toks[(size_t)j].text == U"{") { braceIdx = j; break; }
						if (toks[(size_t)j].text == U"=") { braceIdx = -1; break; }
					}
					if (braceIdx >= 0)
					{
						registerSymbol(ctx, std::u32string(toks[(size_t)i + 1].text), SymbolKind::Namespace, {}, line, toks[(size_t)i + 1].col);
						pushPendingScope(ctx, SymbolKind::Namespace, std::u32string(toks[(size_t)i + 1].text), toks[(size_t)i + 1].col);
						i = braceIdx;
						continue;
					}
					i += 2;
					continue;
				}
				++i;
				continue;
			}

			if (w == U"class" || w == U"struct" || w == U"union")
			{
				SymbolKind k = (w == U"class") ? SymbolKind::Class : (w == U"struct") ? SymbolKind::Struct : SymbolKind::Union;

				if (i + 1 < n && toks[(size_t)i + 1].kind == SymbolToken::Kind::Ident)
				{
					int braceIdx = -1;
					for (int j = i + 2; j < n; ++j)
					{
						if (toks[(size_t)j].kind != SymbolToken::Kind::Punct) continue;
						if (toks[(size_t)j].text == U"{") { braceIdx = j; break; }
						if (toks[(size_t)j].text == U";") { braceIdx = -2; break; }
					}
					if (braceIdx >= 0)
					{
						registerSymbol(ctx, std::u32string(toks[(size_t)i + 1].text), k, {}, line, toks[(size_t)i + 1].col);
						pushPendingScope(ctx, k, std::u32string(toks[(size_t)i + 1].text), toks[(size_t)i + 1].col);
						i = braceIdx;
						continue;
					}
					if (braceIdx == -2)
					{
						registerSymbol(ctx, std::u32string(toks[(size_t)i + 1].text), k, {}, line, toks[(size_t)i + 1].col);
					}
					i += 2;
					continue;
				}
				++i;
				continue;
			}

			if (w == U"enum")
			{
				int nameIdx = i + 1;
				if (nameIdx < n && (toks[(size_t)nameIdx].text == U"class" || toks[(size_t)nameIdx].text == U"struct"))
					++nameIdx;

				int braceIdx = -1;
				int semiIdx = -1;
				for (int j = nameIdx; j < n; ++j)
				{
					if (toks[(size_t)j].kind != SymbolToken::Kind::Punct) continue;
					if (toks[(size_t)j].text == U"{") { braceIdx = j; break; }
					if (toks[(size_t)j].text == U";") { semiIdx = j; break; }
				}

				const bool hasName = (nameIdx < n && toks[(size_t)nameIdx].kind == SymbolToken::Kind::Ident);

				if (braceIdx >= 0)
				{
					if (hasName)
					{
						registerSymbol(ctx, std::u32string(toks[(size_t)nameIdx].text), SymbolKind::Enum, {}, line, toks[(size_t)nameIdx].col);
						pushPendingScope(ctx, SymbolKind::Enum, std::u32string(toks[(size_t)nameIdx].text), toks[(size_t)nameIdx].col);
					}

					ctx.enumBody = true;
					ctx.enumBraceDepth = 0;
					ctx.enumExpectValue = true;
					int next = consumeEnumBody(toks, line, ctx, braceIdx + 1);
					if (next < 0) return;
					i = next;
					continue;
				}
				if (semiIdx >= 0 && hasName)
				{
					registerSymbol(ctx, std::u32string(toks[(size_t)nameIdx].text), SymbolKind::Enum, {}, line, toks[(size_t)nameIdx].col);
					i = semiIdx + 1;
					continue;
				}
				i += 2;
				continue;
			}

			if (w == U"using" && i + 2 < n && toks[(size_t)i + 1].kind == SymbolToken::Kind::Ident && toks[(size_t)i + 2].kind == SymbolToken::Kind::Punct && toks[(size_t)i + 2].text == U"=")
			{
				registerSymbol(ctx, std::u32string(toks[(size_t)i + 1].text), SymbolKind::Typedef, {}, line, toks[(size_t)i + 1].col);
				++i;
				continue;
			}

			if (w == U"typedef")
			{
				int nameIdx = -1;
				for (int j = n - 1; j > i; --j)
				{
					if (toks[(size_t)j].kind == SymbolToken::Kind::Punct && toks[(size_t)j].text == U";")
						continue;
					if (toks[(size_t)j].kind == SymbolToken::Kind::Ident && !isTypeModifier(toks[(size_t)j].text))
					{
						nameIdx = j;
						break;
					}
				}
				if (nameIdx > i)
				{
					registerSymbol(ctx, std::u32string(toks[(size_t)nameIdx].text), SymbolKind::Typedef, {}, line, toks[(size_t)nameIdx].col);
				}
				++i;
				continue;
			}

			++i;
		}

		if (!ctx.scopeStack.empty())
		{
			const int sid = ctx.scopeStack.back();
			const auto k = m_scopes[(size_t)sid].kind;
			if (k == SymbolKind::Namespace || k == SymbolKind::Class || k == SymbolKind::Struct || k == SymbolKind::Union)
			{
				tryParseDeclaration(toks, line, ctx);
			}
		}
	}

	void SymbolIndex::tryParseDeclaration(const std::vector<SymbolToken>& toks, int line, ParseContext& ctx)
	{
		const int n = (int)toks.size();
		if (n < 2) return;

		int parenIdx = -1;
		for (int i = 0; i < n; ++i)
		{
			if (toks[(size_t)i].kind == SymbolToken::Kind::Punct && toks[(size_t)i].text == U"(")
			{
				parenIdx = i; break;
			}
			if (toks[(size_t)i].kind == SymbolToken::Kind::Punct && toks[(size_t)i].text == U";")
				break;
		}

		if (parenIdx >= 2)
		{
			int nameIdx = -1;
			for (int i = parenIdx - 1; i >= 0; --i)
			{
				if (toks[(size_t)i].kind != SymbolToken::Kind::Ident) continue;
				if (isTypeModifier(toks[(size_t)i].text) || isControlKeyword(toks[(size_t)i].text))
					continue;
				nameIdx = i;
				break;
			}
			if (nameIdx >= 1)
			{
				int retIdx = -1;
				for (int i = nameIdx - 1; i >= 0; --i)
				{
					if (toks[(size_t)i].kind != SymbolToken::Kind::Ident) continue;
					if (isTypeModifier(toks[(size_t)i].text)) continue;
					retIdx = i;
					break;
				}
				if (retIdx >= 0)
				{
					registerSymbol(ctx, std::u32string(toks[(size_t)nameIdx].text), SymbolKind::Function, std::u32string(toks[(size_t)retIdx].text), line, toks[(size_t)nameIdx].col);
				}
			}
			return;
		}

		if (toks.back().kind != SymbolToken::Kind::Punct || toks.back().text != U";")
			return;

		int nameIdx = -1;
		for (int i = n - 2; i >= 0; --i)
		{
			if (toks[(size_t)i].kind == SymbolToken::Kind::Punct)
			{
				if (toks[(size_t)i].text == U"=") continue;
				if (toks[(size_t)i].text == U",") break;
				if (toks[(size_t)i].text == U")" || toks[(size_t)i].text == U"(") return;
				if (toks[(size_t)i].text == U">") return;
				continue;
			}
			if (toks[(size_t)i].kind != SymbolToken::Kind::Ident) continue;
			if (isTypeModifier(toks[(size_t)i].text) || isControlKeyword(toks[(size_t)i].text))
				continue;
			nameIdx = i;
			break;
		}
		if (nameIdx < 1) return;

		int typeIdx = -1;
		for (int i = nameIdx - 1; i >= 0; --i)
		{
			if (toks[(size_t)i].kind != SymbolToken::Kind::Ident) continue;
			if (isTypeModifier(toks[(size_t)i].text)) continue;
			typeIdx = i;
			break;
		}
		if (typeIdx < 0) return;

		registerSymbol(ctx, std::u32string(toks[(size_t)nameIdx].text), SymbolKind::Variable, std::u32string(toks[(size_t)typeIdx].text), line, toks[(size_t)nameIdx].col);
	}

	void SymbolIndex::pushPendingScope(ParseContext& ctx, SymbolKind kind, const std::u32string& name, int col)
	{
		const int parent = ctx.scopeStack.back();

		auto it = m_scopes[(size_t)parent].children.find(name);
		int id;
		if (it != m_scopes[(size_t)parent].children.end())
		{
			id = it->second;
		}
		else
		{
			id = (int)m_scopes.size();
			Scope s;
			s.name = name;
			s.kind = kind;
			s.parent = parent;
			s.col = col;
			s.qualified = m_scopes[(size_t)parent].qualified.empty() ? name : m_scopes[(size_t)parent].qualified + U"::" + name;
			m_scopes.push_back(std::move(s));
			m_scopes[(size_t)parent].children[name] = id;
			m_scopeSymbols.emplace_back();
		}

		ctx.scopeStack.push_back(id);
		ctx.pendingScope = true;
	}

	void SymbolIndex::registerSymbol(ParseContext& ctx, std::u32string name, SymbolKind kind, std::u32string typeName, int line, int col)
	{
		if (name.empty()) return;
		const int sid = ctx.scopeStack.back();

		auto& table = m_scopeSymbols[(size_t)sid];

		SymbolKey probe{ std::u32string_view(name), kind };
		if (table.byNameKind.find(probe) != table.byNameKind.end())
			return;

		const int typeNameId = internTypeName(typeName);

		Symbol s;
		s.name = std::move(name);
		s.typeNameId = typeNameId;
		s.kind = kind;
		s.scopeId = sid;
		s.line = line;
		s.col = col;

		const int idx = static_cast<int>(m_symbols.size());
		m_symbols.push_back(std::move(s));

		table.indices.push_back(idx);

		table.byNameKind.emplace(SymbolKey{ std::u32string_view(m_symbols[(size_t)idx].name), kind }, idx);
	}

	int SymbolIndex::internTypeName(const std::u32string& tn)
	{
		if (tn.empty()) return -1;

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
			if (c == U':')
			{
				if (!cur.empty()) { parts.push_back(std::move(cur)); cur.clear(); }
			}
			else cur.push_back(c);
		}
		if (!cur.empty()) parts.push_back(std::move(cur));

		int s = 0;
		for (const auto& p : parts)
		{
			auto it = m_scopes[(size_t)s].children.find(p);
			if (it == m_scopes[(size_t)s].children.end()) return -1;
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
				for (int idx : m_scopeSymbols[(size_t)scopeId].indices)
				{
					if (m_symbols[(size_t)idx].name == name)
						return &m_symbols[(size_t)idx];
				}
			}
			scopeId = m_scopes[(size_t)scopeId].parent;
		}
		return nullptr;
	}

	std::vector<const Symbol*> SymbolIndex::symbolsInScope(int scopeId) const
	{
		std::vector<const Symbol*> out;
		if (scopeId < 0 || scopeId >= static_cast<int>(m_scopeSymbols.size()))
			return out;

		const auto& indices = m_scopeSymbols[(size_t)scopeId].indices;
		out.reserve(indices.size());
		for (int idx : indices)
			out.push_back(&m_symbols[(size_t)idx]);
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
		return it == m_symbolsByName.end() ? nullptr : &m_symbols[(size_t)it->second];
	}

}
