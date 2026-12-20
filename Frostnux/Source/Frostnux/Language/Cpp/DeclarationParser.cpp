#include "fxpch.h"
#include "DeclarationParser.h"
#include "Frostnux/Language/Usr.h"
#include "TypeClause.h"

#include <map>

namespace Frostnux::Language::Cpp
{
	namespace
	{
		constexpr std::size_t kMaxWindow = 256;

		bool IsCallLikeKeyword(std::u32string_view name)
		{
			static constexpr std::u32string_view kKeywords[] =
			{
				U"operator", U"sizeof", U"decltype", U"static_assert", U"alignof", U"alignas", U"assert",
			};

			for (std::u32string_view keyword : kKeywords)
			{
				if (name == keyword)
					return true;
			}

			return false;
		}

		enum class ScopeKind : uint8_t
		{
			Root,
			Namespace,
			Record,
			Enum,
			Block,
		};

		struct Scope
		{
			std::u32string	usr;
			std::u32string	name;
			ScopeKind		kind = ScopeKind::Root;
			int				depth = 0;
		};

		char32_t SigilOf(CppDeclKind kind)
		{
			switch (kind)
			{
			case CppDeclKind::Namespace:	return UsrSigil::Namespace;
			case CppDeclKind::Class:		return UsrSigil::Type;
			case CppDeclKind::Struct:		return UsrSigil::Type;
			case CppDeclKind::Union:		return UsrSigil::Union;
			case CppDeclKind::Enum:			return UsrSigil::Enum;
			case CppDeclKind::Enumerator:	return UsrSigil::Variable;
			case CppDeclKind::Function:		return UsrSigil::Function;
			case CppDeclKind::Method:		return UsrSigil::Function;
			case CppDeclKind::Alias:		return UsrSigil::Alias;
			default:						return UsrSigil::Variable;
			}
		}

		SymbolKind SymbolKindOf(CppDeclKind kind)
		{
			switch (kind)
			{
			case CppDeclKind::Namespace:	return SymbolKind::Namespace;
			case CppDeclKind::Class:		return SymbolKind::Type;
			case CppDeclKind::Struct:		return SymbolKind::Struct;
			case CppDeclKind::Union:		return SymbolKind::Struct;
			case CppDeclKind::Enum:			return SymbolKind::Enum;
			case CppDeclKind::Enumerator:	return SymbolKind::Enumerator;
			case CppDeclKind::Function:		return SymbolKind::Function;
			case CppDeclKind::Method:		return SymbolKind::Method;
			case CppDeclKind::Field:		return SymbolKind::Field;
			case CppDeclKind::Variable:		return SymbolKind::Variable;
			case CppDeclKind::Alias:		return SymbolKind::Alias;
			}
			return SymbolKind::Unknown;
		}

		class Parser
		{
		public:
			Parser(FileId file, const std::vector<ExpandedToken>& tokens, DeclOptions options)
				: m_File(file), m_T(tokens), m_Options(options)
			{
			}

			void Run(std::vector<Definition>& out, DeclStats* stats);

		private:
			[[nodiscard]] std::size_t Size() const { return m_T.size(); }
			[[nodiscard]] std::u32string_view Text(std::size_t i) const { return m_T[i].text; }
			[[nodiscard]] TokenKind KindOf(std::size_t i) const { return m_T[i].token.kind; }
			[[nodiscard]] bool Is(std::size_t i, std::u32string_view s) const { return i < Size() && Text(i) == s; }
			[[nodiscard]] bool IsPunct(std::size_t i, std::u32string_view s) const
			{
				return i < Size() && KindOf(i) == TokenKind::Punct && Text(i) == s;
			}
			[[nodiscard]] bool IsIdent(std::size_t i) const { return i < Size() && KindOf(i) == TokenKind::Identifier; }

			[[nodiscard]] std::size_t MatchPair(std::size_t open, char32_t a, char32_t b) const;
			[[nodiscard]] std::size_t SkipBlock(std::size_t open) const;
			[[nodiscard]] std::size_t SkipTemplate(std::size_t i) const;
			[[nodiscard]] std::size_t SkipAttributes(std::size_t i) const;
			[[nodiscard]] std::size_t StatementEnd(std::size_t i, std::size_t limit) const;

			void Emit(
				std::size_t nameIdx,
				std::u32string_view parentUsr,
				std::u32string_view parentName,
				CppDeclKind kind,
				std::u32string_view sig,
				std::vector<Definition>& out);
			void EmitNamed(
				std::size_t atIdx,
				std::u32string_view name,
				std::u32string_view parentUsr,
				std::u32string_view parentName,
				CppDeclKind kind,
				std::u32string_view sig,
				std::vector<Definition>& out,
				uint8_t flags);
			void EmitNamed(
				std::size_t atIdx,
				std::u32string_view name,
				std::u32string_view parentUsr,
				std::u32string_view parentName,
				CppDeclKind kind,
				std::u32string_view sig,
				std::u32string_view typeText,
				std::vector<Definition>& out,
				uint8_t flags);
			void OpenScope(std::u32string usr, std::u32string name, ScopeKind kind);
			void PopScopeAt(int depth);

			[[nodiscard]] std::u32string_view CurUsr() const { return m_Stack.back().usr; }
			[[nodiscard]] std::u32string_view CurName() const { return m_Stack.back().name; }
			[[nodiscard]] ScopeKind CurKind() const { return m_Stack.back().kind; }

			void HandleNamespace(std::size_t& i, std::vector<Definition>& out);
			void HandleRecord(std::size_t& i, std::vector<Definition>& out);
			void HandleEnum(std::size_t& i, std::vector<Definition>& out);
			void HandleTypedef(std::size_t& i, std::vector<Definition>& out);
			void HandleUsing(std::size_t& i, std::vector<Definition>& out);
			void HandleEnumerator(std::size_t& i, std::vector<Definition>& out);
			bool HandleCallLike(std::size_t& i, std::vector<Definition>& out);
			void HandleDeclarators(std::size_t k, std::size_t end, std::vector<Definition>& out);
			void HandleForHeader(std::size_t paren, std::size_t end, std::vector<Definition>& out);
			void OpenBlockScope();

			FileId								m_File;
			const std::vector<ExpandedToken>&	m_T;
			DeclOptions							m_Options;
			std::vector<Scope>					m_Stack;
			std::map<std::u32string, std::pair<std::u32string, ScopeKind>> m_ByName;
			int									m_Depth = 0;
			std::size_t							m_BlockSeq = 0;
		};

		std::size_t Parser::MatchPair(std::size_t open, char32_t a, char32_t b) const
		{
			if (open >= Size())
				return Size();

			int level = 0;

			for (std::size_t i = open; i < Size(); ++i)
			{
				if (KindOf(i) != TokenKind::Punct)
					continue;

				const std::u32string_view s = Text(i);

				if (s.size() == 1 && s[0] == a)
					++level;
				else if (s.size() == 1 && s[0] == b)
				{
					--level;
					if (level == 0)
						return i;
				}
			}

			return Size();
		}

		std::size_t Parser::SkipBlock(std::size_t open) const
		{
			const std::size_t close = MatchPair(open, U'{', U'}');
			return close >= Size() ? Size() : close + 1;
		}

		std::size_t Parser::SkipTemplate(std::size_t i) const
		{
			std::size_t j = i + 1;

			if (!IsPunct(j, U"<"))
				return j;

			int level = 0;

			for (std::size_t k = j; k < Size(); ++k)
			{
				if (KindOf(k) != TokenKind::Punct)
					continue;

				const std::u32string_view s = Text(k);

				if (s == U"<")
					++level;
				else if (s == U">")
				{
					--level;
					if (level <= 0)
						return k + 1;
				}
				else if (s == U">>")
				{
					level -= 2;
					if (level <= 0)
						return k + 1;
				}
			}

			return j;
		}

		std::size_t Parser::SkipAttributes(std::size_t i) const
		{
			std::size_t k = i;

			while (k < Size())
			{
				if (IsPunct(k, U"["))
				{
					const std::size_t close = MatchPair(k, U'[', U']');
					k = close >= Size() ? Size() : close + 1;
					continue;
				}

				if (Is(k, U"__attribute__") && IsPunct(k + 1, U"("))
				{
					const std::size_t close = MatchPair(k + 1, U'(', U')');
					k = close >= Size() ? Size() : close + 1;
					continue;
				}

				break;
			}

			return k;
		}

		std::size_t Parser::StatementEnd(std::size_t i, std::size_t limit) const
		{
			int par = 0;
			int ang = 0;
			int brk = 0;

			for (std::size_t k = i; k < Size() && (k - i) < limit; ++k)
			{
				if (KindOf(k) != TokenKind::Punct)
					continue;

				const std::u32string_view s = Text(k);

				if (s == U"(") ++par;
				else if (s == U")")
				{
					if (par > 0) --par;
				}
				else if (s == U"[") ++brk;
				else if (s == U"]")
				{
					if (brk > 0) --brk;
				}
				else if (s == U"<") ++ang;
				else if (s == U">")
				{
					if (ang > 0) --ang;
				}
				else if (s == U">>")
				{
					ang = ang >= 2 ? ang - 2 : 0;
				}
				else if (par == 0 && brk == 0)
				{
					if (s == U";" || s == U"{" || s == U"}")
						return k;
				}
			}

			return Size();
		}

		void Parser::Emit(
			std::size_t nameIdx,
			std::u32string_view parentUsr,
			std::u32string_view parentName,
			CppDeclKind kind,
			std::u32string_view sig,
			std::vector<Definition>& out)
		{
			EmitNamed(nameIdx, Text(nameIdx), parentUsr, parentName, kind, sig, {}, out, CppDefNone);
		}

		void Parser::EmitNamed(
			std::size_t atIdx,
			std::u32string_view name,
			std::u32string_view parentUsr,
			std::u32string_view parentName,
			CppDeclKind kind,
			std::u32string_view sig,
			std::vector<Definition>& out,
			uint8_t flags)
		{
			EmitNamed(atIdx, name, parentUsr, parentName, kind, sig, {}, out, flags);
		}

		void Parser::EmitNamed(
			std::size_t atIdx,
			std::u32string_view name,
			std::u32string_view parentUsr,
			std::u32string_view parentName,
			CppDeclKind kind,
			std::u32string_view sig,
			std::u32string_view typeText,
			std::vector<Definition>& out,
			uint8_t flags)
		{
			Definition d;
			d.usr = UsrAppend(parentUsr, SigilOf(kind), name);
			d.parentUsr.assign(parentUsr.begin(), parentUsr.end());
			d.typeText.assign(typeText.begin(), typeText.end());

			if (parentName.empty())
				d.qualifiedName.assign(name.begin(), name.end());
			else
			{
				d.qualifiedName.assign(parentName.begin(), parentName.end());
				d.qualifiedName.append(U"::");
				d.qualifiedName.append(name.begin(), name.end());
			}

			d.signature.assign(sig.begin(), sig.end());
			d.file = m_File;
			d.offset = m_T[atIdx].token.offset;
			d.line = m_T[atIdx].token.line;
			d.column = m_T[atIdx].token.column;
			d.kind = SymbolKindOf(kind);
			d.flags = flags;
			d.hasBody = (flags & CppDefHasBody) != 0;

			ScopeKind scopeKind = ScopeKind::Root;
			bool indexed = true;

			switch (kind)
			{
			case CppDeclKind::Namespace:	scopeKind = ScopeKind::Namespace; break;
			case CppDeclKind::Class:
			case CppDeclKind::Struct:
			case CppDeclKind::Union:		scopeKind = ScopeKind::Record; break;
			case CppDeclKind::Enum:			scopeKind = ScopeKind::Enum; break;
			default:						indexed = false; break;
			}

			if (indexed && !d.qualifiedName.empty() && m_ByName.find(d.qualifiedName) == m_ByName.end())
				m_ByName.emplace(d.qualifiedName, std::make_pair(d.usr, scopeKind));

			out.push_back(std::move(d));
		}

		void Parser::OpenScope(std::u32string usr, std::u32string name, ScopeKind kind)
		{
			++m_Depth;

			Scope s;
			s.usr = std::move(usr);
			s.name = std::move(name);
			s.kind = kind;
			s.depth = m_Depth;

			m_Stack.push_back(std::move(s));
		}

		void Parser::PopScopeAt(int depth)
		{
			while (m_Stack.size() > 1 && m_Stack.back().depth == depth)
				m_Stack.pop_back();
		}

		void Parser::HandleNamespace(std::size_t& i, std::vector<Definition>& out)
		{
			std::size_t k = i + 1;

			if (!IsIdent(k))
			{
				i = k;
				return;
			}

			if (IsPunct(k + 1, U"="))
			{
				Emit(k, CurUsr(), CurName(), CppDeclKind::Alias, {}, out);
				const std::size_t end = StatementEnd(k, 64);
				i = end >= Size() ? Size() : end + 1;
				return;
			}

			std::u32string parentUsr(CurUsr());
			std::u32string parentName(CurName());
			std::u32string lastUsr;
			std::u32string lastQName;

			while (IsIdent(k))
			{
				Emit(k, parentUsr, parentName, CppDeclKind::Namespace, {}, out);

				if (!out.empty())
					out.back().isScope = true;

				const std::u32string_view name = Text(k);

				lastUsr = UsrAppend(parentUsr, UsrSigil::Namespace, name);

				if (parentName.empty())
					lastQName.assign(name.begin(), name.end());
				else
				{
					lastQName = parentName;
					lastQName.append(U"::");
					lastQName.append(name.begin(), name.end());
				}

				if (IsPunct(k + 1, U"::") && IsIdent(k + 2))
				{
					parentUsr = lastUsr;
					parentName = lastQName;
					k += 2;
					continue;
				}

				++k;
				break;
			}

			std::size_t b = k;
			while (b < Size() && !IsPunct(b, U"{") && !IsPunct(b, U";"))
				++b;

			if (IsPunct(b, U"{"))
				OpenScope(lastUsr, lastQName, ScopeKind::Namespace);

			i = b >= Size() ? Size() : b + 1;
		}

		void Parser::HandleRecord(std::size_t& i, std::vector<Definition>& out)
		{
			const std::u32string_view kw = Text(i);
			std::size_t k = SkipAttributes(i + 1);

			std::size_t nameIdx = 0;
			bool have = false;
			std::size_t stop = k;

			for (; stop < Size(); ++stop)
			{
				if (IsPunct(stop, U"{") || IsPunct(stop, U";") || IsPunct(stop, U":"))
					break;

				if (IsIdent(stop) && Text(stop) != U"final")
				{
					nameIdx = stop;
					have = true;
				}
			}

			if (stop >= Size())
			{
				i = Size();
				return;
			}

			if (!have)
			{
				i = IsPunct(stop, U"{") ? SkipBlock(stop) : stop + 1;
				return;
			}

			bool elaborated = false;
			for (std::size_t j = k; j < stop; ++j)
			{
				if (IsPunct(j, U"*") || IsPunct(j, U"&"))
				{
					elaborated = true;
					break;
				}
			}

			if (elaborated)
			{
				++i;
				return;
			}

			CppDeclKind kind = CppDeclKind::Struct;
			if (kw == U"class")
				kind = CppDeclKind::Class;
			else if (kw == U"union")
				kind = CppDeclKind::Union;

			std::size_t b = stop;
			if (!IsPunct(b, U"{"))
				b = StatementEnd(b, kMaxWindow);

			Emit(nameIdx, CurUsr(), CurName(), kind, {}, out);

			if (!out.empty())
				out.back().isScope = true;

			if (IsPunct(stop, U":") && !out.empty())
			{
				std::size_t segStart = stop + 1;
				int depth = 0;

				for (std::size_t j = stop + 1; j < b; ++j)
				{
					if (IsPunct(j, U"<"))
					{
						++depth;
						continue;
					}

					if (IsPunct(j, U">"))
					{
						if (depth > 0)
							--depth;
						continue;
					}

					if (IsPunct(j, U">>"))
					{
						depth = depth > 1 ? depth - 2 : 0;
						continue;
					}

					if (depth == 0 && IsPunct(j, U","))
					{
						const CppType base = ParseTypeClause(m_T, segStart, j);

						if (base.kind == CppTypeKind::Named && !base.name.empty())
							out.back().bases.push_back(base.name);

						segStart = j + 1;
					}
				}

				const CppType tail = ParseTypeClause(m_T, segStart, b);

				if (tail.kind == CppTypeKind::Named && !tail.name.empty())
					out.back().bases.push_back(tail.name);
			}

			if (IsPunct(b, U"{"))
			{
				std::u32string name(Text(nameIdx));
				std::u32string usr = UsrAppend(CurUsr(), SigilOf(kind), name);
				std::u32string qname = CurName().empty() ? name : std::u32string(CurName()) + U"::" + name;
				OpenScope(std::move(usr), std::move(qname), ScopeKind::Record);
			}

			i = b >= Size() ? Size() : b + 1;
		}

		void Parser::HandleEnum(std::size_t& i, std::vector<Definition>& out)
		{
			std::size_t k = SkipAttributes(i + 1);

			if (Is(k, U"class") || Is(k, U"struct"))
				++k;

			std::size_t nameIdx = 0;
			bool have = false;

			if (IsIdent(k))
			{
				nameIdx = k;
				have = true;
				++k;
			}

			std::size_t b = k;
			while (b < Size() && !IsPunct(b, U"{") && !IsPunct(b, U";"))
				++b;

			if (have)
			{
				Emit(nameIdx, CurUsr(), CurName(), CppDeclKind::Enum, {}, out);

				if (!out.empty())
					out.back().isScope = true;
			}

			if (have && IsPunct(b, U"{"))
			{
				std::u32string name(Text(nameIdx));
				std::u32string usr = UsrAppend(CurUsr(), UsrSigil::Enum, name);
				std::u32string qname = CurName().empty() ? name : std::u32string(CurName()) + U"::" + name;
				OpenScope(std::move(usr), std::move(qname), ScopeKind::Enum);
			}

			i = b >= Size() ? Size() : b + 1;
		}

		void Parser::HandleEnumerator(std::size_t& i, std::vector<Definition>& out)
		{
			Emit(i, CurUsr(), CurName(), CppDeclKind::Enumerator, {}, out);

			int par = 0;
			std::size_t k = i + 1;

			for (; k < Size(); ++k)
			{
				if (IsPunct(k, U"(")) ++par;
				else if (IsPunct(k, U")"))
				{
					if (par > 0) --par;
				}
				else if (par == 0 && (IsPunct(k, U",") || IsPunct(k, U"}")))
					break;
			}

			if (k < Size() && IsPunct(k, U","))
				i = k + 1;
			else
				i = k;
		}

		void Parser::HandleTypedef(std::size_t& i, std::vector<Definition>& out)
		{
			std::size_t k = i + 1;
			const std::size_t end = StatementEnd(k, 512);

			if (end >= Size())
			{
				i = Size();
				return;
			}

			if (IsPunct(end, U"{"))
			{
				std::size_t after = SkipBlock(end);

				if (IsIdent(after) && IsPunct(after + 1, U";"))
				{
					Emit(after, CurUsr(), CurName(), CppDeclKind::Alias, {}, out);
					i = after + 2;
					return;
				}

				i = after;
				return;
			}

			std::size_t nameIdx = 0;
			bool have = false;

			for (std::size_t j = k; j < end; ++j)
			{
				if (IsIdent(j))
				{
					nameIdx = j;
					have = true;
				}
			}

			if (have)
				Emit(nameIdx, CurUsr(), CurName(), CppDeclKind::Alias, {}, out);

			i = end + 1;
		}

		void Parser::HandleUsing(std::size_t& i, std::vector<Definition>& out)
		{
			const std::size_t k = i + 1;
			const std::size_t end = StatementEnd(k, 256);

			if (IsIdent(k) && IsPunct(k + 1, U"="))
				Emit(k, CurUsr(), CurName(), CppDeclKind::Alias, {}, out);

			i = end >= Size() ? Size() : end + 1;
		}

		void Parser::OpenBlockScope()
		{
			const std::string digits = std::to_string(++m_BlockSeq);

			std::u32string tile;
			tile.append(U"$");

			for (const char c : digits)
				tile.push_back(static_cast<char32_t>(c));

			OpenScope(UsrAppend(CurUsr(), UsrSigil::Block, tile), {}, ScopeKind::Block);
		}

		void Parser::HandleForHeader(std::size_t paren, std::size_t end, std::vector<Definition>& out)
		{
			if (!IsPunct(paren, U"("))
				return;

			const std::size_t close = MatchPair(paren, U'(', U')');
			const std::size_t stop = close < Size() && close < end ? close : end;

			if (stop <= paren + 1)
				return;

			int depth = 0;
			std::size_t firstStop = stop;

			for (std::size_t j = paren + 1; j < stop; ++j)
			{
				if (IsPunct(j, U"(") || IsPunct(j, U"<") || IsPunct(j, U"["))
				{
					++depth;
					continue;
				}

				if (IsPunct(j, U")") || IsPunct(j, U">") || IsPunct(j, U"]"))
				{
					if (depth > 0)
						--depth;
					continue;
				}

				if (depth == 0 && (IsPunct(j, U";") || IsPunct(j, U":")))
				{
					firstStop = j;
					break;
				}
			}

			if (firstStop > paren + 1)
				HandleDeclarators(paren + 1, firstStop, out);
		}

		bool Parser::HandleCallLike(std::size_t& i, std::vector<Definition>& out)
		{
			std::size_t k = SkipAttributes(i);

			if (k >= Size())
			{
				i = Size();
				return false;
			}

			const std::size_t end = StatementEnd(k, kMaxWindow);

			if (end >= Size())
			{
				i = Size();
				return false;
			}

			std::size_t paren = end;
			for (std::size_t j = k; j < end; ++j)
			{
				if (IsPunct(j, U"("))
				{
					paren = j;
					break;
				}
			}

			bool emitted = false;

			if (Text(k) == U"for")
				HandleForHeader(paren, end, out);

			const bool inBlock = CurKind() == ScopeKind::Block;
			std::u32string bodyUsr;
			std::u32string bodyName;

			bool hasInit = false;
			for (std::size_t j = k; j < paren && j < end; ++j)
			{
				if (IsPunct(j, U"="))
				{
					hasInit = true;
					break;
				}
			}

			if (!inBlock && !hasInit && paren < end && paren > k && IsIdent(paren - 1))
			{
				const std::size_t nameIdx = paren - 1;
				const std::u32string_view name = Text(nameIdx);

				bool blocked = false;
				std::vector<std::size_t> parts;
				std::u32string head;

				std::size_t p = nameIdx;
				if (p >= 1 && IsPunct(p - 1, U"~"))
				{
					head = U"~";

					if (p >= 3 && IsPunct(p - 2, U"::") && IsIdent(p - 3))
						p -= 3;
				}

				if (IsIdent(p))
				{
					parts.push_back(p);
					while (p >= 2 && IsPunct(p - 1, U"::") && IsIdent(p - 2))
					{
						p -= 2;
						parts.insert(parts.begin(), p);
					}
				}

				if (parts.empty())
					blocked = true;
				else if (parts.front() > k && (IsPunct(parts.front() - 1, U".") || IsPunct(parts.front() - 1, U"->")))
					blocked = true;

				if (!blocked && !IsCallLikeKeyword(name))
				{
					const std::size_t close = MatchPair(paren, U'(', U')');
					const std::size_t last = close >= Size() ? paren : close;

					std::u32string sig;
					for (std::size_t j = paren; j <= last && j < Size(); ++j)
						sig.append(Text(j).begin(), Text(j).end());

					std::u32string tile(head);
					tile.append(Text(parts.back()).begin(), Text(parts.back()).end());

					const bool hasBody = close < Size() && IsPunct(close + 1, U"{");

					std::u32string parentUsr(CurUsr());
					std::u32string parentName(CurName());
					CppDeclKind kind = CurKind() == ScopeKind::Record ? CppDeclKind::Method : CppDeclKind::Function;
					uint8_t dflags = hasBody ? CppDefHasBody : CppDefNone;

					if (parts.size() > 1)
					{
						std::u32string qualified;
						for (std::size_t j = 0; j + 1 < parts.size(); ++j)
						{
							if (!qualified.empty())
								qualified.append(U"::");
							qualified.append(Text(parts[j]));
						}

						std::u32string candidate = CurName().empty() ? qualified : std::u32string(CurName()) + U"::" + qualified;
						auto it = m_ByName.find(candidate);

						if (it == m_ByName.end())
						{
							it = m_ByName.find(qualified);
							if (it != m_ByName.end())
								candidate = qualified;
						}

						if (it != m_ByName.end())
						{
							parentUsr = it->second.first;
							parentName = candidate;
							kind = it->second.second == ScopeKind::Record ? CppDeclKind::Method : CppDeclKind::Function;
						}
						else
						{
							parentUsr.assign(CurUsr().begin(), CurUsr().end());
							for (std::size_t j = 0; j + 1 < parts.size(); ++j)
								parentUsr = UsrAppend(parentUsr, UsrSigil::Type, Text(parts[j]));

							parentName = std::move(candidate);
							kind = CppDeclKind::Method;
							dflags = CppDefUnqualifiedScope | (hasBody ? CppDefHasBody : CppDefNone);
						}
					}

					EmitNamed(nameIdx, tile, parentUsr, parentName, kind, sig, FormatType(ParseTypeClause(m_T, k, nameIdx)), out, dflags);

					if (hasBody)
					{
						bodyUsr = UsrAppend(parentUsr, SigilOf(kind), tile);
						bodyName = tile;
					}

					emitted = true;
				}
			}
			else if (k < end)
			{
				if (paren >= end || hasInit)
					HandleDeclarators(k, end, out);
			}

			if (IsPunct(end, U"{"))
			{
				const std::u32string_view head = Text(k);
				const bool control = head == U"if" || head == U"for" || head == U"while" || head == U"switch"
					|| head == U"do" || head == U"else" || head == U"try" || head == U"catch";

				if (!bodyUsr.empty() && m_Options.indexBodies)
				{
					OpenScope(std::move(bodyUsr), std::move(bodyName), ScopeKind::Block);
					i = end + 1;
				}
				else if (control && m_Options.indexBodies)
				{
					OpenBlockScope();
					i = end + 1;
				}
				else
				{
					i = SkipBlock(end);
				}
			}
			else
			{
				i = end + 1;
			}

			return emitted;
		}

		void Parser::HandleDeclarators(std::size_t k, std::size_t end, std::vector<Definition>& out)
		{
			if (k >= end)
				return;

			const std::u32string_view first = Text(k);

			if (first == U"return" || first == U"goto" || first == U"delete" || first == U"throw"
				|| first == U"public" || first == U"private" || first == U"protected" || first == U"friend"
				|| first == U"template" || first == U"static_assert" || first == U"case" || first == U"default"
				|| first == U"break" || first == U"continue" || first == U"else" || first == U"sizeof"
				|| first == U"if" || first == U"for" || first == U"while" || first == U"switch" || first == U"do"
				|| first == U"catch" || first == U"try" || first == U"new" || first == U"co_await" || first == U"co_return")
				return;

			auto nameOf = [&](std::size_t s, std::size_t e) -> std::size_t
			{
				std::size_t idx = 0;
				bool have = false;
				int depth = 0;

				for (std::size_t j = s; j < e; ++j)
				{
					if (IsPunct(j, U"(") || IsPunct(j, U"<") || IsPunct(j, U"["))
					{
						++depth;
						continue;
					}

					if (IsPunct(j, U")") || IsPunct(j, U">") || IsPunct(j, U"]"))
					{
						if (depth > 0)
							--depth;
						continue;
					}

					if (IsPunct(j, U">>"))
					{
						depth -= 2;

						if (depth < 0)
							depth = 0;
						continue;
					}

					if (depth > 0)
						continue;

					if (IsPunct(j, U"="))
						break;

					if (IsIdent(j))
					{
						idx = j;
						have = true;
					}
				}

				return have ? idx : 0;
			};

			std::size_t segStart = k;
			bool haveType = false;
			std::u32string typeText;
			int depth = 0;

			for (std::size_t j = k; j <= end; ++j)
			{
				const bool atEnd = j >= end;

				if (!atEnd)
				{
					if (IsPunct(j, U"(") || IsPunct(j, U"[") || IsPunct(j, U"{") || IsPunct(j, U"<"))
					{
						++depth;
						continue;
					}

					if (IsPunct(j, U")") || IsPunct(j, U"]") || IsPunct(j, U"}") || IsPunct(j, U">"))
					{
						if (depth > 0)
							--depth;
						continue;
					}

					if (IsPunct(j, U">>"))
					{
						depth -= 2;

						if (depth < 0)
							depth = 0;
						continue;
					}

					if (depth > 0 || !IsPunct(j, U","))
						continue;
				}

				const std::size_t nameIdx = nameOf(segStart, j);

				if (nameIdx != 0)
				{
					if (!haveType)
					{
						if (nameIdx <= segStart)
							return;

						const CppType type = ParseTypeClause(m_T, segStart, nameIdx);

						if (type.kind == CppTypeKind::Unknown || type.name.empty())
							return;

						if (type.kind == CppTypeKind::Builtin && type.name == U"void" && type.pointers == 0)
							return;

						typeText = FormatType(type);
						haveType = true;
					}

					const bool blocked = nameIdx > segStart && (IsPunct(nameIdx - 1, U".") || IsPunct(nameIdx - 1, U"->") || IsPunct(nameIdx - 1, U"::"));

					if (!blocked)
					{
						const CppDeclKind kind = CurKind() == ScopeKind::Record ? CppDeclKind::Field : CppDeclKind::Variable;
						EmitNamed(nameIdx, Text(nameIdx), CurUsr(), CurName(), kind, {}, typeText, out, CppDefNone);
					}
				}

				segStart = j + 1;
			}
		}

		void Parser::Run(std::vector<Definition>& out, DeclStats* stats)
		{
			Scope root;
			root.usr = UsrRoot(LangId::Cpp);
			root.kind = ScopeKind::Root;
			root.depth = 0;
			m_Stack.push_back(std::move(root));

			std::size_t i = 0;

			while (i < Size())
			{
				if (IsPunct(i, U"{"))
				{
					++m_Depth;
					++i;
					continue;
				}

				if (IsPunct(i, U"}"))
				{
					PopScopeAt(m_Depth);
					if (m_Depth > 0)
						--m_Depth;
					++i;
					continue;
				}

				if (Is(i, U"namespace"))
				{
					HandleNamespace(i, out);
					continue;
				}

				if (Is(i, U"class") || Is(i, U"struct") || Is(i, U"union"))
				{
					HandleRecord(i, out);
					continue;
				}

				if (Is(i, U"enum"))
				{
					HandleEnum(i, out);
					continue;
				}

				if (Is(i, U"template"))
				{
					i = SkipTemplate(i);
					continue;
				}

				if (Is(i, U"typedef"))
				{
					HandleTypedef(i, out);
					continue;
				}

				if (Is(i, U"using"))
				{
					HandleUsing(i, out);
					continue;
				}

				if (Is(i, U"extern"))
				{
					i += (i + 1 < Size() && KindOf(i + 1) == TokenKind::String) ? 2 : 1;
					continue;
				}

				if ((Is(i, U"public") || Is(i, U"private") || Is(i, U"protected")) && IsPunct(i + 1, U":"))
				{
					i += 2;
					continue;
				}

				if (CurKind() == ScopeKind::Enum && IsIdent(i))
				{
					HandleEnumerator(i, out);
					continue;
				}

				if (IsPunct(i, U";") || IsPunct(i, U",") || IsPunct(i, U":") || IsPunct(i, U"(") || IsPunct(i, U")") || IsPunct(i, U"[") || IsPunct(i, U"]"))
				{
					++i;
					continue;
				}

				if (KindOf(i) == TokenKind::Identifier || KindOf(i) == TokenKind::Keyword || KindOf(i) == TokenKind::Number || KindOf(i) == TokenKind::String)
				{
					HandleCallLike(i, out);
					continue;
				}

				++i;
			}

			if (stats)
			{
				stats->declarations = out.size();
				stats->skipped = 0;
			}
		}
	}

	void ParseDeclarations(FileId file, const std::vector<ExpandedToken>& tokens, std::vector<Definition>& out, DeclStats* stats, DeclOptions options)
	{
		Parser p(file, tokens, options);
		p.Run(out, stats);
	}
}
