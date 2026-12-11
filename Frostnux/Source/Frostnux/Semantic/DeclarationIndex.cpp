#include "fxpch.h"
#include "DeclarationIndex.h"
#include "Frostnux/Language/Cpp/Lexer.h"
#include "Frostnux/UI/CodeEditor/TextBuffer.h"

#include <algorithm>
#include <cctype>

namespace Frostnux::Semantic {

	using namespace Language::Cpp;

	namespace {

		constexpr size_t kMaxSignature = 160;

		[[nodiscard]] std::string CollapseWhitespace(const std::string& text, size_t limit = kMaxSignature)
		{
			std::string out;
			out.reserve(std::min(text.size(), limit));

			bool lastWasSpace = true;
			for (char c : text)
			{
				const bool isSpace = (c == ' ' || c == '\t' || c == '\r' || c == '\n');
				if (isSpace)
				{
					if (!lastWasSpace)
						out.push_back(' ');
					lastWasSpace = true;
				}
				else
				{
					out.push_back(c);
					lastWasSpace = false;
				}

				if (out.size() >= limit)
					break;
			}

			while (!out.empty() && out.back() == ' ')
				out.pop_back();

			return out;
		}

		[[nodiscard]] std::string JoinScope(std::string_view parent, std::string_view name)
		{
			if (parent.empty())
				return std::string(name);
			if (name.empty())
				return std::string(parent);

			std::string out;
			out.reserve(parent.size() + name.size() + 2);
			out.append(parent);
			out += "::";
			out.append(name);
			return out;
		}

		struct ScopeState
		{
			std::string	qualified;
			DeclKind	kind = DeclKind::Namespace;
			int			depthAtOpen = 0;
		};

		[[nodiscard]] bool IsTypeishKeyword(std::u32string_view text)
		{
			static const char* const words[] =
			{
				"void", "bool", "char", "short", "int", "long", "float", "double", "signed", "unsigned",
				"auto", "const", "volatile", "struct", "class", "enum", "union", "typename", "wchar_t",
				"char8_t", "char16_t", "char32_t", "decltype",
			};

			for (const char* w : words)
			{
				size_t i = 0;
				bool same = true;
				for (; i < text.size() && w[i] != '\0'; ++i)
				{
					if (text[i] > 0x7F || static_cast<unsigned char>(w[i]) != static_cast<unsigned char>(text[i]))
					{
						same = false;
						break;
					}
				}
				if (same && i == text.size() && w[i] == '\0')
					return true;
			}
			return false;
		}

	}

	std::string_view DeclarationIndex::Intern(std::string_view text)
	{
		if (text.empty())
			return {};

		const auto it = m_PoolLookup.find(text);
		if (it != m_PoolLookup.end())
			return it->second;

		m_Pool.emplace_back(text);
		const std::string_view view(m_Pool.back());
		m_PoolLookup.emplace(view, view);
		return view;
	}

	std::string DeclarationIndex::QualifiedKey(std::string_view scope, std::string_view name) const
	{
		if (scope.empty() || name.empty())
			return JoinScope(scope, name);

		std::string key;
		key.reserve(scope.size() + name.size() + 2);
		key.append(scope);
		key += "::";
		key.append(name);
		return key;
	}

	std::string DeclarationIndex::QualifiedNameOf(const Declaration& decl) const
	{
		return JoinScope(decl.scope, decl.name);
	}

	const std::vector<Declaration>* DeclarationIndex::DeclarationsOf(const std::string& path) const
	{
		const auto it = m_Files.find(path);
		return it == m_Files.end() ? nullptr : &it->second.decls;
	}

	void DeclarationIndex::Clear()
	{
		m_Files.clear();
		m_ByQualified.clear();
		m_ByName.clear();
		m_Pool.clear();
		m_PoolLookup.clear();
		m_DeclarationCount = 0;
	}

	void DeclarationIndex::IndexEntry(FileEntry& entry)
	{
		const std::string* owner = &entry.path;

		for (const auto& d : entry.decls)
		{
			m_ByQualified[QualifiedKey(d.scope, d.name)].push_back(DeclarationHit{ owner, &d });
			m_ByName[d.name].push_back(DeclarationHit{ owner, &d });
			++m_DeclarationCount;
		}
	}

	void DeclarationIndex::UnindexEntry(FileEntry& entry)
	{
		const std::string* owner = &entry.path;

		auto drop = [owner](auto& map, const auto& key)
			{
				auto it = map.find(key);
				if (it == map.end())
					return;

				auto& hits = it->second;
				hits.erase(std::remove_if(hits.begin(), hits.end(),
					[owner](const DeclarationHit& hit) { return hit.file == owner; }), hits.end());

				if (hits.empty())
					map.erase(it);
			};

		for (const auto& d : entry.decls)
		{
			drop(m_ByQualified, QualifiedKey(d.scope, d.name));
			drop(m_ByName, d.name);
			--m_DeclarationCount;
		}
	}

	void DeclarationIndex::RemoveFile(const std::string& path)
	{
		const auto it = m_Files.find(path);
		if (it == m_Files.end())
			return;

		UnindexEntry(it->second);
		m_Files.erase(it);
	}

	void DeclarationIndex::IndexFile(const std::string& path, std::u32string_view source)
	{
		const std::vector<Token> tokens = Lexer::Tokenize(source);
		IndexFile(path, source, tokens);
	}

	void DeclarationIndex::IndexFile(const std::string& path, std::u32string_view source, const std::vector<Token>& tokens)
	{
		auto it = m_Files.find(path);

		if (it == m_Files.end())
		{
			FileEntry entry;
			entry.path = path;
			Parse(source, tokens, entry.decls);

			const auto inserted = m_Files.emplace(path, std::move(entry));
			IndexEntry(inserted.first->second);
			return;
		}

		UnindexEntry(it->second);
		it->second.decls.clear();
		Parse(source, tokens, it->second.decls);
		IndexEntry(it->second);
	}

	std::vector<DeclarationHit> DeclarationIndex::FindQualified(std::string_view qualifiedName) const
	{
		const auto it = m_ByQualified.find(QualifiedKey(std::string_view{}, qualifiedName));
		if (it == m_ByQualified.end())
			return {};
		return it->second;
	}

	std::vector<DeclarationHit> DeclarationIndex::FindByName(std::string_view name, std::size_t maxResults) const
	{
		const auto it = m_ByName.find(name);
		if (it == m_ByName.end())
			return {};

		std::vector<DeclarationHit> out = it->second;
		if (out.size() > maxResults)
			out.resize(maxResults);
		return out;
	}

	void DeclarationIndex::Parse(std::u32string_view source, const std::vector<Token>& toks, std::vector<Declaration>& out)
	{
		std::vector<ScopeState> scopes;
		scopes.push_back(ScopeState{ std::string(), DeclKind::Namespace, 0 });

		int depth = 0;
		size_t stmtStart = 0;
		bool pendingOpen = false;
		std::string pendingQualified;
		DeclKind pendingKind = DeclKind::Namespace;

		auto sig = [&](size_t i) -> size_t
			{
				do { ++i; } while (i < toks.size() && toks[i].kind == TokenKind::Comment);
				return i;
			};

		auto textAt = [&](size_t i) { return Lexer::TextOf(source, toks[i]); };

		auto addWithScope = [&](const std::string& scope, std::string name, DeclKind kind, int line, int column, uint32_t offset, std::string signature, std::string typeText)
			{
				Declaration d;
				d.name = Intern(name);
				d.scope = Intern(scope);
				d.kind = kind;
				d.line = line;
				d.column = column;
				d.nameOffset = offset;
				d.signature = std::move(signature);
				d.typeText = Intern(typeText);
				out.push_back(std::move(d));
			};

		auto add = [&](std::string name, DeclKind kind, int line, int column, uint32_t offset, std::string signature, std::string typeText)
			{
				addWithScope(scopes.back().qualified, std::move(name), kind, line, column, offset, std::move(signature), std::move(typeText));
			};

		auto appendText = [&](std::string& target, size_t from, size_t to)
			{
				for (size_t k = from; k < to && k < toks.size(); ++k)
				{
					if (toks[k].kind == TokenKind::Comment)
						continue;
					if (toks[k].kind == TokenKind::Preprocessor)
						continue;
					const auto piece = u32_to_utf8(textAt(k));
					if (!target.empty())
						target.push_back(' ');
					target += piece;
				}
				target = CollapseWhitespace(target);
			};

		for (size_t i = 0; i < toks.size(); ++i)
		{
			const Token& t = toks[i];
			if (t.kind == TokenKind::Comment)
				continue;

			if (t.kind == TokenKind::EndOfFile)
				break;

			const std::u32string_view text = textAt(i);

			if (t.kind == TokenKind::Preprocessor)
			{
				const std::string line = u32_to_utf8(text);
				const size_t definePos = line.find("define");
				if (definePos != std::string::npos)
				{
					size_t p = definePos + 6;
					while (p < line.size() && (line[p] == ' ' || line[p] == '\t'))
						++p;

					size_t q = p;
					while (q < line.size() && (std::isalnum(static_cast<unsigned char>(line[q])) || line[q] == '_'))
						++q;

					if (q > p)
					{
						add(line.substr(p, q - p), DeclKind::Macro, t.line, t.column,
							t.offset + static_cast<uint32_t>(p), CollapseWhitespace(line), std::string());
					}
				}
				stmtStart = i + 1;
				continue;
			}

			if (t.kind == TokenKind::Punct)
			{
				if (text == U"{")
				{
					++depth;
					if (pendingOpen)
					{
						scopes.push_back(ScopeState{ pendingQualified, pendingKind, depth });
						pendingOpen = false;
					}
					stmtStart = i + 1;
					continue;
				}

				if (text == U"}")
				{
					if (scopes.size() > 1 && depth <= scopes.back().depthAtOpen)
						scopes.pop_back();
					--depth;
					stmtStart = i + 1;
					pendingOpen = false;
					continue;
				}

				if (text == U";")
				{
					if (!pendingOpen && depth == scopes.back().depthAtOpen)
					{
						size_t significant = 0;
						bool hasParen = false;
						for (size_t k = stmtStart; k < i; ++k)
						{
							if (toks[k].kind == TokenKind::Comment || toks[k].kind == TokenKind::Preprocessor)
								continue;
							++significant;
							if (toks[k].kind == TokenKind::Punct && textAt(k) == U"(")
								hasParen = true;
						}

						if (significant >= 2 && !hasParen && toks[stmtStart].kind != TokenKind::Punct)
						{
							const DeclKind kind = (scopes.back().kind == DeclKind::Class || scopes.back().kind == DeclKind::Struct
								|| scopes.back().kind == DeclKind::Union) ? DeclKind::Field : DeclKind::Variable;

							const std::string statement = u32_to_utf8(source.substr(toks[stmtStart].offset, toks[i].offset - toks[stmtStart].offset));

							std::vector<std::pair<size_t, size_t>> segments;
							size_t segmentBegin = stmtStart;
							for (size_t k = stmtStart; k < i; ++k)
							{
								if (toks[k].kind == TokenKind::Comment || toks[k].kind == TokenKind::Preprocessor)
									continue;
								if (toks[k].kind == TokenKind::Punct && textAt(k) == U",")
								{
									segments.push_back({ segmentBegin, k });
									segmentBegin = k + 1;
								}
							}
							segments.push_back({ segmentBegin, i });

							std::string sharedType;

							for (size_t si = 0; si < segments.size(); ++si)
							{
								size_t begin = segments[si].first;
								size_t end = segments[si].second;
								size_t nameIdx = SIZE_MAX;

								for (size_t k = begin; k < end; ++k)
								{
									if (toks[k].kind == TokenKind::Comment || toks[k].kind == TokenKind::Preprocessor)
										continue;
									if (textAt(k) == U"=" || textAt(k) == U"{")
									{
										end = k;
										break;
									}
									if (toks[k].kind == TokenKind::Identifier)
										nameIdx = k;
								}

								if (nameIdx == SIZE_MAX || nameIdx == begin)
									continue;

								if (si == 0)
								{
									appendText(sharedType, begin, nameIdx);
									if (sharedType.empty())
										continue;
								}

								add(u32_to_utf8(textAt(nameIdx)), kind, toks[nameIdx].line, toks[nameIdx].column,
									toks[nameIdx].offset, CollapseWhitespace(statement), sharedType);
							}
						}
					}

					stmtStart = i + 1;
					pendingOpen = false;
					continue;
				}

				continue;
			}

			if (t.kind == TokenKind::Keyword && text == U"namespace")
			{
				std::string name;
				size_t j = sig(i);
				while (j < toks.size() && toks[j].kind != TokenKind::EndOfFile)
				{
					const auto piece = textAt(j);
					if (piece == U"{")
						break;
					if (piece == U";" || piece == U"(")
						break;
					if (!name.empty())
						name.push_back(' ');
					name += u32_to_utf8(piece);
					j = sig(j);
				}

				name = CollapseWhitespace(name, 64);
				std::string joined;
				for (size_t k = 0; k < name.size(); ++k)
					if (name[k] != ' ')
						joined.push_back(name[k]);

				if (!joined.empty())
					add(joined, DeclKind::Namespace, t.line, t.column, t.offset, u32_to_utf8(source.substr(t.offset, toks[j].offset - t.offset)), std::string());

				pendingOpen = true;
				pendingKind = DeclKind::Namespace;
				pendingQualified = JoinScope(scopes.back().qualified, joined);
				stmtStart = i + 1;
				continue;
			}

			if (t.kind == TokenKind::Keyword && (text == U"class" || text == U"struct" || text == U"union" || text == U"enum"))
			{
				DeclKind kind = DeclKind::Class;
				if (text == U"struct") kind = DeclKind::Struct;
				else if (text == U"union") kind = DeclKind::Union;
				else if (text == U"enum") kind = DeclKind::Enum;

				size_t j = sig(i);
				if (text == U"enum" && j < toks.size())
				{
					const auto piece = textAt(j);
					if (piece == U"class" || piece == U"struct")
						j = sig(j);
				}

				if (j < toks.size() && toks[j].kind == TokenKind::Identifier)
				{
					const Token& nameTok = toks[j];

					size_t k = j;
					size_t bodyOrEnd = k;
					while (k < toks.size() && toks[k].kind != TokenKind::EndOfFile)
					{
						const auto piece = textAt(k);
						if (piece == U"{" || piece == U";")
							break;
						k = sig(k);
					}
					bodyOrEnd = k;

					if (bodyOrEnd < toks.size())
					{
						const bool opensBody = (textAt(bodyOrEnd) == U"{");
						add(u32_to_utf8(textAt(j)), kind, nameTok.line, nameTok.column, nameTok.offset,
							CollapseWhitespace(u32_to_utf8(source.substr(t.offset, toks[bodyOrEnd].offset - t.offset))), std::string());

						if (opensBody)
						{
							pendingOpen = true;
							pendingKind = kind;
							pendingQualified = JoinScope(scopes.back().qualified, u32_to_utf8(textAt(j)));
						}

						if (opensBody)
							i = bodyOrEnd - 1;
						else
							i = bodyOrEnd;

						stmtStart = i + 1;
						continue;
					}
				}
			}

			if (t.kind == TokenKind::Keyword && text == U"using")
			{
				size_t j = sig(i);
				if (j < toks.size() && toks[j].kind == TokenKind::Identifier)
				{
					const Token& nameTok = toks[j];
					const size_t k = sig(j);
					if (k < toks.size() && textAt(k) == U"=")
					{
						size_t end = sig(k);
						while (end < toks.size() && toks[end].kind != TokenKind::EndOfFile && textAt(end) != U";")
							end = sig(end);

						add(u32_to_utf8(textAt(j)), DeclKind::TypeAlias, nameTok.line, nameTok.column, nameTok.offset,
							CollapseWhitespace(u32_to_utf8(source.substr(t.offset, toks[end].offset - t.offset))), std::string());
					}
				}
				continue;
			}

			const bool declScope = (depth == scopes.back().depthAtOpen);

			if (t.kind == TokenKind::Identifier && declScope)
			{
				const size_t j = sig(i);
				if (j >= toks.size())
					continue;

				const bool nextIsParen = (toks[j].kind == TokenKind::Punct && textAt(j) == U"(");
				if (nextIsParen)
				{
					const std::string name = u32_to_utf8(text);

					size_t k = j;
					int parenDepth = 0;
					while (k < toks.size() && toks[k].kind != TokenKind::EndOfFile)
					{
						const auto piece = textAt(k);
						if (piece == U"(") ++parenDepth;
						else if (piece == U")")
						{
							--parenDepth;
							if (parenDepth == 0)
								break;
						}
						++k;
					}

					if (k < toks.size())
					{
						size_t after = sig(k);
						while (after < toks.size())
						{
							const auto piece = textAt(after);
							if (toks[after].kind == TokenKind::Keyword && (piece == U"const" || piece == U"noexcept" || piece == U"override" || piece == U"final"))
							{
								after = sig(after);
								continue;
							}
							break;
						}

						const bool looksLikeDecl = after < toks.size() &&
							(textAt(after) == U"{" || textAt(after) == U";" || textAt(after) == U":");

						if (looksLikeDecl)
						{
							const DeclKind kind = (scopes.back().kind == DeclKind::Class || scopes.back().kind == DeclKind::Struct
								|| scopes.back().kind == DeclKind::Union) ? DeclKind::Method : DeclKind::Function;

							std::string signature = u32_to_utf8(source.substr(toks[stmtStart].offset, toks[k].offset + toks[k].length - toks[stmtStart].offset));

							std::string qualifier;
							{
								size_t probe = i;
								while (probe >= 2)
								{
									if (!(toks[probe - 1].kind == TokenKind::Punct && textAt(probe - 1) == U"::"))
										break;
									if (toks[probe - 2].kind != TokenKind::Identifier)
										break;

									const std::string piece = u32_to_utf8(textAt(probe - 2));
									qualifier = qualifier.empty() ? piece : (piece + "::" + qualifier);
									probe -= 2;
								}
							}

							std::string scope = scopes.back().qualified;
							if (!qualifier.empty())
								scope = scope.empty() ? qualifier : (scope + "::" + qualifier);

							addWithScope(scope, name, kind, t.line, t.column, t.offset, CollapseWhitespace(signature), std::string());

							if (textAt(after) == U"{")
							{
								i = after - 1;
								stmtStart = after;
							}
							else
							{
								i = k;
								stmtStart = k + 1;
							}
							continue;
						}
					}
				}
			}

			if (t.kind == TokenKind::Identifier && scopes.back().kind == DeclKind::Enum && depth == scopes.back().depthAtOpen)
			{
				const size_t j = sig(i);
				const auto nextText = (j < toks.size()) ? textAt(j) : std::u32string_view{};
				if (nextText == U"," || nextText == U"=" || nextText == U"}")
				{
					add(u32_to_utf8(text), DeclKind::EnumMember, t.line, t.column, t.offset, u32_to_utf8(text), std::string());
				}
			}
		}
	}

}