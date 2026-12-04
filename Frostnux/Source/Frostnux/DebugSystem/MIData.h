#pragma once
#include <string>
#include <vector>
#include <map>
#include <cstdint>

namespace Frostnux {

	namespace MI {

		enum class RecordType : uint8_t { Result, Async, Notify, Console, Log, Target, Unknown };

		struct Value;
		using Tuple = std::map<std::string, Value>;
		using List = std::vector<Value>;

		struct Value
		{
			enum class Kind : uint8_t { Null, Str, Int, Float, Tuple, List };
			Kind kind = Kind::Null;
			std::string	str;
			long long	i = 0;
			double		f = 0.0;
			Tuple		tuple;
			List		list;

			[[nodiscard]] std::string AsString() const
			{
				switch (kind)
				{
				case Kind::Str:		return str;
				case Kind::Int:		return std::to_string(i);
				case Kind::Float:	return std::to_string(f);
				default:			return {};
				}
			}
			[[nodiscard]] long long AsInt() const
			{
				if (kind == Kind::Int) return i;
				if (kind == Kind::Str) { try { return std::stoll(str); } catch (...) { return 0; } }
				return 0;
			}
			[[nodiscard]] const Value* Find(const std::string& key) const
			{
				auto it = tuple.find(key);
				return it == tuple.end() ? nullptr : &it->second;
			}
			[[nodiscard]] std::string GetStr(const std::string& key, const std::string& def = {}) const
			{
				const Value* v = Find(key);
				return v ? v->AsString() : def;
			}
			[[nodiscard]] long long GetInt(const std::string& key, long long def = 0) const
			{
				const Value* v = Find(key);
				return v ? v->AsInt() : def;
			}
		};

		struct Record
		{
			RecordType	type = RecordType::Unknown;
			std::string	token;
			std::string	m_class;
			Tuple		args;
			std::string	streamText;

			[[nodiscard]] const Value* Find(const std::string& key) const
			{
				auto it = args.find(key);
				return it == args.end() ? nullptr : &it->second;
			}
			[[nodiscard]] std::string GetStr(const std::string& key, const std::string& def = {}) const
			{
				const Value* v = Find(key);
				return v ? v->AsString() : def;
			}
			[[nodiscard]] long long GetInt(const std::string& key, long long def = 0) const
			{
				const Value* v = Find(key);
				return v ? v->AsInt() : def;
			}
		};

		struct Frame
		{
			int level = 0;
			std::string func;
			std::string file;
			std::string fullname;
			int line = 0;
			std::string addr;
		};

		struct Variable
		{
			std::string name;
			std::string value;
			std::string type;
			bool hasChildren = false;
		};

		struct Breakpoint
		{
			int id = 0;
			std::string file;
			std::string fullname;
			int line = 0;
			bool enabled = true;
		};

	}

}
