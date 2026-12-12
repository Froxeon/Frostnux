#include "fxpch.h"
#include "ReferenceFinder.h"
#include "MemberResolver.h"
#include "Frostnux/Language/FileTable.h"
#include "Frostnux/Language/Usr.h"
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
		using Language::Cpp::ExpandedToken;
		using Language::Definition;

		struct TokenRef
		{
			std::u32string_view	text;
			uint32_t			offset = 0;
			uint32_t			length = 0;
			uint32_t			line = 0;
			uint32_t			column = 0;
			TokenKind			kind = TokenKind::EndOfFile;
		};

		bool IsPunct(const TokenRef& t, std::u32string_view s)
		{
			return t.kind == TokenKind::Punct && t.text == s;
		}

		bool IsIdent(const TokenRef& t)
		{
			return t.kind == TokenKind::Identifier;
		}

		bool ReachesRecord(const UsrIndex& index, const UsrEntry* record, std::u32string_view targetUsr, int depth)
		{
			if (!record || depth > 8)
				return false;

			if (record->usr == targetUsr)
				return true;

			if (const auto* kids = index.ChildrenOf(record->usr))
			{
				for (const auto& k : *kids)
				{
					if (k.usr == targetUsr)
						return true;
				}
			}

			for (const auto& base : record->bases)
			{
				const UsrEntry* parent = ResolveRecord(index, base);

				if (parent && ReachesRecord(index, parent, targetUsr, depth + 1))
					return true;
			}

			return false;
		}

		const UsrEntry* ObjectTypeRecord(const UsrIndex& index, const std::vector<const UsrEntry*>& entries, std::u32string_view objectName, uint32_t before)
		{
			const UsrEntry* best = nullptr;

			for (const auto* e : entries)
			{
				if (!e || e->name != objectName || e->offset > before)
					continue;

				if (e->kind != static_cast<uint8_t>(Language::Cpp::CppDeclKind::Variable)
					&& e->kind != static_cast<uint8_t>(Language::Cpp::CppDeclKind::Field))
					continue;

				if (!best || e->offset >= best->offset)
					best = e;
			}

			if (!best || best->typeText.empty())
				return nullptr;

			return ResolveRecord(index, TypeNameOf(best->typeText));
		}

		bool ParentIsNamespace(const UsrIndex& index, const UsrEntry& entry)
		{
			if (entry.parentUsr.empty())
				return true;

			const UsrEntry* parent = index.BestDefinition(entry.parentUsr, std::string());

			if (!parent)
				return false;

			return parent->kind == static_cast<uint8_t>(Language::Cpp::CppDeclKind::Namespace);
		}

		bool EndsWithQualified(std::u32string_view chain, std::u32string_view qualified)
		{
			if (chain == qualified)
				return true;

			if (chain.size() <= qualified.size() + 2)
				return false;

			const std::size_t at = chain.size() - qualified.size() - 2;

			if (chain.substr(at, 2) != U"::")
				return false;

			return chain.substr(at + 2) == qualified;
		}
	}

	std::vector<ReferenceHit> FindReferences(const UsrIndex& index, const std::vector<std::string>& files, std::u32string_view targetUsr, std::size_t limit)
	{
		std::vector<ReferenceHit> out;

		const UsrEntry* target = index.BestDefinition(targetUsr, std::string());

		if (!target || target->name.empty())
			return out;

		const bool namespaceParent = ParentIsNamespace(index, *target);

		for (const auto& path : files)
		{
			if (path == "<std>")
				continue;

			std::u32string text;
			std::string error;

			if (!Language::LoadFileText(path, text, error))
				continue;

			std::vector<const UsrEntry*> entries;
			index.CollectFileEntries(path, entries);

			const std::vector<Token> raw = Lexer::Tokenize(text);

			std::vector<TokenRef> tokens;
			tokens.reserve(raw.size());

			for (const auto& token : raw)
			{
				if (token.kind == TokenKind::Comment || token.kind == TokenKind::Preprocessor)
					continue;

				TokenRef r;
				r.text = Lexer::TextOf(text, token);
				r.offset = token.offset;
				r.length = token.length;
				r.line = token.line;
				r.column = token.column;
				r.kind = token.kind;

				tokens.push_back(r);
			}

			for (std::size_t i = 0; i < tokens.size(); ++i)
			{
				const TokenRef& t = tokens[i];

				if (!IsIdent(t) || t.text != target->name)
					continue;

				bool hit = false;
				bool declaration = false;

				if (path == target->path && t.offset == target->offset)
				{
					hit = true;
					declaration = true;
				}
				else if (i >= 2 && (IsPunct(tokens[i - 1], U".") || IsPunct(tokens[i - 1], U"->")) && IsIdent(tokens[i - 2]))
				{
					const UsrEntry* record = ObjectTypeRecord(index, entries, tokens[i - 2].text, t.offset);

					if (record && ReachesRecord(index, record, targetUsr, 0))
						hit = true;
				}
				else if (i >= 2 && IsPunct(tokens[i - 1], U"::") && IsIdent(tokens[i - 2]))
				{
					std::size_t p = i - 2;
					std::u32string chain(tokens[p].text);

					while (p >= 2 && IsPunct(tokens[p - 1], U"::") && IsIdent(tokens[p - 2]))
					{
						p -= 2;

						std::u32string head(tokens[p].text);
						head.append(U"::");
						head.append(chain);
						chain = std::move(head);
					}

					chain.append(U"::");
					chain.append(t.text);

					if (EndsWithQualified(chain, target->qualifiedName))
						hit = true;
				}
				else if (namespaceParent)
				{
					hit = true;
				}
				else
				{
					const auto targetKind = static_cast<Language::Cpp::CppDeclKind>(target->kind);

					if (targetKind == Language::Cpp::CppDeclKind::Method || targetKind == Language::Cpp::CppDeclKind::Field)
					{
						const std::u32string scope = EnclosingRecordUsr(index, path, t.offset);

						if (!scope.empty() && scope == target->parentUsr)
							hit = true;
					}
				}

				if (!hit)
					continue;

				ReferenceHit r;
				r.path = path;
				r.line = t.line;
				r.column = t.column;
				r.offset = t.offset;
				r.length = t.length;
				r.declaration = declaration;

				out.push_back(std::move(r));

				if (out.size() >= limit)
				{
					std::stable_sort(out.begin(), out.end(), [](const ReferenceHit& a, const ReferenceHit& b)
						{
							if (a.path != b.path)
								return a.path < b.path;
							return a.offset < b.offset;
						});

					return out;
				}
			}
		}

		std::stable_sort(out.begin(), out.end(), [](const ReferenceHit& a, const ReferenceHit& b)
			{
				if (a.path != b.path)
					return a.path < b.path;
				return a.offset < b.offset;
			});

		return out;
	}

	std::u32string ApplyRename(std::u32string_view text, const std::vector<ReferenceHit>& hits, std::u32string_view newName)
	{
		std::u32string out(text);

		std::vector<const ReferenceHit*> ordered;
		ordered.reserve(hits.size());

		for (const auto& h : hits)
			ordered.push_back(&h);

		std::stable_sort(ordered.begin(), ordered.end(), [](const ReferenceHit* a, const ReferenceHit* b)
			{
				return a->offset > b->offset;
			});

		for (const auto* h : ordered)
		{
			if (h->offset > out.size())
				continue;

			const std::size_t length = std::min<std::size_t>(h->length, out.size() - h->offset);

			out.replace(h->offset, length, newName);
		}

		return out;
	}
}