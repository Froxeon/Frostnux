#include "fxpch.h"
#include "MIParser.h"

namespace Frostnux {

	namespace MI {

		void Parser::SkipWS(Cursor& c)
		{
			while (!c.eof() && (*c.p == ' ' || *c.p == '\t')) c.advance();
		}

		std::string Parser::ParseCString(Cursor& c)
		{
			if (c.peek() != '"') return {};
			c.advance();
			std::string out;
			while (!c.eof() && *c.p != '"')
			{
				char ch = *c.p;
				if (ch == '\\' && c.p + 1 < c.end)
				{
					char n = *(c.p + 1);
					switch (n)
					{
					case 'n': out += '\n'; break;
					case 't': out += '\t'; break;
					case 'r': out += '\r'; break;
					case '"': out += '"';  break;
					case '\\':out += '\\'; break;
					default: out += n;
					}
					c.p += 2;
				}
				else { out += ch; c.advance(); }
			}
			if (c.peek() == '"') c.advance();
			return out;
		}

		Value Parser::ParseTuple(Cursor& c)
		{
			Value v; v.kind = Value::Kind::Tuple;
			if (c.peek() != '{') return v;
			c.advance();
			while (!c.eof() && c.peek() != '}')
			{
				SkipWS(c);
				std::string key;
				while (!c.eof() && *c.p != '=' && *c.p != ',' && *c.p != '}') { key += *c.p; c.advance(); }
				if (c.peek() == '=') { c.advance(); v.tuple[key] = ParseValue(c); }
				else break;
				SkipWS(c);
				if (c.peek() == ',') { c.advance(); SkipWS(c); }
			}
			if (c.peek() == '}') c.advance();
			return v;
		}

		Value Parser::ParseList(Cursor& c)
		{
			Value v; v.kind = Value::Kind::List;
			if (c.peek() != '[') return v;
			c.advance();
			SkipWS(c);
			if (c.peek() == ']') { c.advance(); return v; }
			while (!c.eof())
			{
				v.list.push_back(ParseValue(c));
				SkipWS(c);
				if (c.peek() == ',') { c.advance(); SkipWS(c); continue; }
				break;
			}
			if (c.peek() == ']') c.advance();
			return v;
		}

		Value Parser::ParseNumberOrIdent(Cursor& c)
		{
			Value v;
			std::string s;
			while (!c.eof() && *c.p != ',' && *c.p != '}' && *c.p != ']') { s += *c.p; c.advance(); }

			bool isInt = !s.empty();
			for (char ch : s)
			{
				if (!isdigit((unsigned char)ch) && ch != '-')
				{
					isInt = false;
					break;
				}
			}

			if (isInt && !s.empty())
			{
				v.kind = Value::Kind::Int;
				try
				{
					v.i = std::stoll(s);
				}
				catch (...)
				{
					v.kind = Value::Kind::Str;
					v.str = s;
				}
			}
			else
			{
				v.kind = Value::Kind::Str;
				v.str = s;
			}
			return v;
		}

		Value Parser::ParseValue(Cursor& c)
		{
			SkipWS(c);
			char ch = c.peek();
			if (ch == '"') { Value v; v.kind = Value::Kind::Str; v.str = ParseCString(c); return v; }
			if (ch == '{') return ParseTuple(c);
			if (ch == '[') return ParseList(c);
			return ParseNumberOrIdent(c);
		}

		Record Parser::ParseLine(const std::string& line)
		{
			Record r;
			if (line.empty()) return r;

			Cursor c{ line.c_str(), line.c_str() + line.size() };

			while (!c.eof() && isdigit((unsigned char)*c.p)) { r.token += *c.p; c.advance(); }
			if (c.eof()) return r;

			char lead = *c.p;
			switch (lead)
			{
			case '^': r.type = RecordType::Result;  c.advance(); break;
			case '*': r.type = RecordType::Async;   c.advance(); break;
			case '=': r.type = RecordType::Notify;  c.advance(); break;
			case '~': r.type = RecordType::Console; c.advance();
				r.streamText = ParseCString(c); return r;
			case '&': r.type = RecordType::Log;     c.advance();
				r.streamText = ParseCString(c); return r;
			case '@': r.type = RecordType::Target;  c.advance();
				r.streamText = ParseCString(c); return r;
			default:  return r;
			}

			while (!c.eof() && *c.p != ',') { r.m_class += *c.p; c.advance(); }

			if (c.peek() == ',')
			{
				c.advance();
				SkipWS(c);
				while (!c.eof())
				{
					std::string key;
					while (!c.eof() && *c.p != '=') { key += *c.p; c.advance(); }
					if (c.peek() == '=') { c.advance(); r.args[key] = ParseValue(c); }
					else break;
					SkipWS(c);
					if (c.peek() == ',') { c.advance(); SkipWS(c); continue; }
					break;
				}
			}
			return r;
		}

	}

}
