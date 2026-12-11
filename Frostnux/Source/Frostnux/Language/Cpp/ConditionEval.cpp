#include "fxpch.h"
#include "ConditionEval.h"
#include "Frostnux/Language/Cpp/Lexer.h"

#include <deque>

namespace Frostnux::Language::Cpp
{
	namespace
	{
		bool IsPunctText(const ExpandedToken& t, std::u32string_view s)
		{
			return t.token.kind == TokenKind::Punct && t.text == s;
		}

		std::int64_t ParseNumber(std::u32string_view raw, bool& ok)
		{
			ok = true;

			std::u32string s;
			s.reserve(raw.size());
			for (char32_t c : raw)
			{
				if (c != U'\'')
					s.push_back(c);
			}

			int base = 10;
			std::size_t i = 0;

			if (s.size() > 2 && s[0] == U'0' && (s[1] == U'x' || s[1] == U'X')) { base = 16; i = 2; }
			else if (s.size() > 2 && s[0] == U'0' && (s[1] == U'b' || s[1] == U'B')) { base = 2; i = 2; }
			else if (s.size() > 1 && s[0] == U'0') { base = 8; i = 1; }

			std::int64_t v = 0;
			bool any = false;

			for (; i < s.size(); ++i)
			{
				const char32_t c = s[i];
				int d = -1;
				if (c >= U'0' && c <= U'9') d = static_cast<int>(c - U'0');
				else if (c >= U'a' && c <= U'f') d = 10 + static_cast<int>(c - U'a');
				else if (c >= U'A' && c <= U'F') d = 10 + static_cast<int>(c - U'A');

				if (d < 0 || d >= base)
					break;

				v = v * base + d;
				any = true;
			}

			ok = any;
			return v;
		}

		std::int64_t ParseChar(std::u32string_view s)
		{
			if (s.size() < 3)
				return 0;

			const std::u32string_view body = s.substr(1, s.size() - 2);
			if (body.empty())
				return 0;
			if (body[0] != U'\\')
				return static_cast<std::int64_t>(body[0]);
			if (body.size() < 2)
				return 0;

			switch (body[1])
			{
			case U'n':  return '\n';
			case U't':  return '\t';
			case U'r':  return '\r';
			case U'0':  return 0;
			case U'\\': return '\\';
			case U'\'': return '\'';
			case U'"':  return '"';
			default:    return 0;
			}
		}

		class CondParser
		{
		public:
			explicit CondParser(const std::vector<ExpandedToken>& t) : m_T(t) {}

			bool Parse(std::int64_t& out)
			{
				if (!ParseConditional(out))
					return false;
				return m_Pos >= m_T.size();
			}

		private:
			const ExpandedToken* Peek() const
			{
				return m_Pos >= m_T.size() ? nullptr : &m_T[m_Pos];
			}

			bool PeekIs(std::u32string_view s) const
			{
				const ExpandedToken* t = Peek();
				return t && t->text == s;
			}

			void Next() { ++m_Pos; }

			static int PrecOf(std::u32string_view op)
			{
				if (op == U"||") return 1;
				if (op == U"&&") return 2;
				if (op == U"|")  return 3;
				if (op == U"^")  return 4;
				if (op == U"&")  return 5;
				if (op == U"==" || op == U"!=") return 6;
				if (op == U"<" || op == U">" || op == U"<=" || op == U">=") return 7;
				if (op == U"<<" || op == U">>") return 8;
				if (op == U"+" || op == U"-") return 9;
				if (op == U"*" || op == U"/" || op == U"%") return 10;
				return 0;
			}

			static std::int64_t Apply(std::u32string_view op, std::int64_t a, std::int64_t b)
			{
				if (op == U"||") return (a || b) ? 1 : 0;
				if (op == U"&&") return (a && b) ? 1 : 0;
				if (op == U"|")  return a | b;
				if (op == U"^")  return a ^ b;
				if (op == U"&")  return a & b;
				if (op == U"==") return a == b ? 1 : 0;
				if (op == U"!=") return a != b ? 1 : 0;
				if (op == U"<")  return a < b ? 1 : 0;
				if (op == U">")  return a > b ? 1 : 0;
				if (op == U"<=") return a <= b ? 1 : 0;
				if (op == U">=") return a >= b ? 1 : 0;
				if (op == U"<<") return (b >= 0 && b < 64) ? (a << b) : 0;
				if (op == U">>") return (b >= 0 && b < 64) ? (a >> b) : 0;
				if (op == U"+")  return a + b;
				if (op == U"-")  return a - b;
				if (op == U"*")  return a * b;
				if (op == U"/")  return b ? a / b : 0;
				if (op == U"%")  return b ? a % b : 0;
				return 0;
			}

			bool ParseConditional(std::int64_t& v)
			{
				if (!ParseBinary(v, 1))
					return false;

				if (PeekIs(U"?"))
				{
					Next();

					std::int64_t a = 0;
					std::int64_t b = 0;

					if (!ParseConditional(a))
						return false;
					if (!PeekIs(U":"))
						return false;

					Next();

					if (!ParseConditional(b))
						return false;

					v = v ? a : b;
				}

				return true;
			}

			bool ParseBinary(std::int64_t& v, int minPrec)
			{
				if (!ParseUnary(v))
					return false;

				for (;;)
				{
					const ExpandedToken* t = Peek();
					if (!t || t->token.kind != TokenKind::Punct)
						break;

					const int prec = PrecOf(t->text);
					if (prec == 0 || prec < minPrec)
						break;

					const std::u32string_view op = t->text;
					Next();

					std::int64_t rhs = 0;
					if (!ParseBinary(rhs, prec + 1))
						return false;

					v = Apply(op, v, rhs);
				}

				return true;
			}

			bool ParseUnary(std::int64_t& v)
			{
				const ExpandedToken* t = Peek();
				if (!t)
					return false;

				if (t->token.kind == TokenKind::Punct)
				{
					if (t->text == U"!")
					{
						Next();
						if (!ParseUnary(v)) return false;
						v = v ? 0 : 1;
						return true;
					}
					if (t->text == U"~")
					{
						Next();
						if (!ParseUnary(v)) return false;
						v = ~v;
						return true;
					}
					if (t->text == U"-")
					{
						Next();
						if (!ParseUnary(v)) return false;
						v = -v;
						return true;
					}
					if (t->text == U"+")
					{
						Next();
						return ParseUnary(v);
					}
					if (t->text == U"(")
					{
						Next();
						if (!ParseConditional(v)) return false;
						if (!PeekIs(U")")) return false;
						Next();
						return true;
					}
					return false;
				}

				if (t->token.kind == TokenKind::Number)
				{
					bool ok = true;
					v = ParseNumber(t->text, ok);
					Next();
					return ok;
				}

				if (t->token.kind == TokenKind::Character)
				{
					v = ParseChar(t->text);
					Next();
					return true;
				}

				if (t->token.kind == TokenKind::Identifier)
				{
					v = 0;
					Next();
					return true;
				}

				return false;
			}

			const std::vector<ExpandedToken>&	m_T;
			std::size_t							m_Pos = 0;
		};
	}

	EvalResult EvaluateCondition(const Directive& d, MacroTable& macros, std::vector<PPNote>& notes)
	{
		EvalResult r;

		std::vector<ExpandedToken> src;
		src.reserve(d.args.size());
		for (const Token& t : d.args)
		{
			ExpandedToken e;
			e.token = t;
			e.text = Lexer::TextOf(d.text, t);
			src.push_back(e);
		}

		std::deque<std::u32string> pool;
		std::vector<ExpandedToken> first;
		first.reserve(src.size());

		std::size_t i = 0;
		while (i < src.size())
		{
			if (src[i].token.kind == TokenKind::Identifier && src[i].text == U"defined")
			{
				std::size_t j = i + 1;
				std::u32string_view name;

				if (j < src.size() && IsPunctText(src[j], U"("))
				{
					++j;
					if (j >= src.size() || src[j].token.kind != TokenKind::Identifier) { r.ok = false; return r; }
					name = src[j].text;
					++j;
					if (j >= src.size() || !IsPunctText(src[j], U")")) { r.ok = false; return r; }
					++j;
				}
				else if (j < src.size() && src[j].token.kind == TokenKind::Identifier)
				{
					name = src[j].text;
					++j;
				}
				else
				{
					r.ok = false;
					return r;
				}

				pool.emplace_back(macros.Find(name) ? U"1" : U"0");

				ExpandedToken e;
				e.token.kind = TokenKind::Number;
				e.text = pool.back();
				first.push_back(e);

				i = j;
				continue;
			}

			first.push_back(src[i]);
			++i;
		}

		std::vector<ExpandedToken> expanded;
		macros.ExpandPrepared(std::move(first), expanded, notes);

		if (expanded.empty())
		{
			r.ok = false;
			return r;
		}

		CondParser p(expanded);
		std::int64_t v = 0;

		if (!p.Parse(v))
		{
			r.ok = false;
			return r;
		}

		r.value = (v != 0);
		return r;
	}
}