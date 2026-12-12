#include "fxpch.h"
#include "StdLibrary.h"
#include "Frostnux/Language/Usr.h"
#include "Frostnux/Language/Cpp/DeclarationParser.h"

namespace Frostnux::Semantic
{
	namespace
	{
		using Language::UsrAppend;
		using Language::UsrRoot;
		namespace UsrSigil = Language::UsrSigil;
		using Language::LangId;
		using Language::Cpp::CppDeclKind;

		struct MemberSpec
		{
			const char32_t*	name;
			const char32_t*	type;
			bool			isFunction;
		};

		struct TypeSpec
		{
			const char32_t*			name;
			const char32_t*			base;
			CppDeclKind				kind;
			const MemberSpec*		members;
			std::size_t				count;
		};

		constexpr MemberSpec kString[] =
		{
			{ U"size", U"size_t", true },
			{ U"length", U"size_t", true },
			{ U"empty", U"bool", true },
			{ U"clear", U"void", true },
			{ U"c_str", U"const char*", true },
			{ U"data", U"const char*", true },
			{ U"substr", U"std::string", true },
			{ U"find", U"size_t", true },
			{ U"rfind", U"size_t", true },
			{ U"append", U"std::string&", true },
			{ U"push_back", U"void", true },
			{ U"pop_back", U"void", true },
			{ U"resize", U"void", true },
			{ U"reserve", U"void", true },
			{ U"begin", U"iterator", true },
			{ U"end", U"iterator", true },
			{ U"at", U"char&", true },
			{ U"front", U"char&", true },
			{ U"back", U"char&", true },
			{ U"starts_with", U"bool", true },
			{ U"ends_with", U"bool", true },
		};

		constexpr MemberSpec kStringView[] =
		{
			{ U"size", U"size_t", true },
			{ U"length", U"size_t", true },
			{ U"empty", U"bool", true },
			{ U"data", U"const char*", true },
			{ U"substr", U"std::string_view", true },
			{ U"find", U"size_t", true },
			{ U"begin", U"iterator", true },
			{ U"end", U"iterator", true },
			{ U"front", U"char&", true },
			{ U"back", U"char&", true },
			{ U"remove_prefix", U"void", true },
			{ U"remove_suffix", U"void", true },
		};

		constexpr MemberSpec kVector[] =
		{
			{ U"size", U"size_t", true },
			{ U"empty", U"bool", true },
			{ U"clear", U"void", true },
			{ U"push_back", U"void", true },
			{ U"emplace_back", U"T&", true },
			{ U"pop_back", U"void", true },
			{ U"resize", U"void", true },
			{ U"reserve", U"void", true },
			{ U"capacity", U"size_t", true },
			{ U"shrink_to_fit", U"void", true },
			{ U"begin", U"iterator", true },
			{ U"end", U"iterator", true },
			{ U"front", U"T&", true },
			{ U"back", U"T&", true },
			{ U"data", U"T*", true },
			{ U"at", U"T&", true },
			{ U"erase", U"iterator", true },
			{ U"insert", U"iterator", true },
		};

		constexpr MemberSpec kArray[] =
		{
			{ U"size", U"size_t", true },
			{ U"empty", U"bool", true },
			{ U"front", U"T&", true },
			{ U"back", U"T&", true },
			{ U"data", U"T*", true },
			{ U"begin", U"iterator", true },
			{ U"end", U"iterator", true },
			{ U"at", U"T&", true },
			{ U"fill", U"void", true },
		};

		constexpr MemberSpec kDeque[] =
		{
			{ U"size", U"size_t", true },
			{ U"empty", U"bool", true },
			{ U"clear", U"void", true },
			{ U"push_back", U"void", true },
			{ U"push_front", U"void", true },
			{ U"pop_back", U"void", true },
			{ U"pop_front", U"void", true },
			{ U"begin", U"iterator", true },
			{ U"end", U"iterator", true },
			{ U"front", U"T&", true },
			{ U"back", U"T&", true },
			{ U"at", U"T&", true },
		};

		constexpr MemberSpec kMap[] =
		{
			{ U"size", U"size_t", true },
			{ U"empty", U"bool", true },
			{ U"clear", U"void", true },
			{ U"insert", U"value_type", true },
			{ U"emplace", U"value_type", true },
			{ U"erase", U"size_t", true },
			{ U"find", U"iterator", true },
			{ U"count", U"size_t", true },
			{ U"contains", U"bool", true },
			{ U"at", U"V&", true },
			{ U"begin", U"iterator", true },
			{ U"end", U"iterator", true },
		};

		constexpr MemberSpec kSet[] =
		{
			{ U"size", U"size_t", true },
			{ U"empty", U"bool", true },
			{ U"clear", U"void", true },
			{ U"insert", U"value_type", true },
			{ U"erase", U"size_t", true },
			{ U"find", U"iterator", true },
			{ U"count", U"size_t", true },
			{ U"contains", U"bool", true },
			{ U"begin", U"iterator", true },
			{ U"end", U"iterator", true },
		};

		constexpr MemberSpec kPair[] =
		{
			{ U"first", U"T1", false },
			{ U"second", U"T2", false },
		};

		constexpr MemberSpec kOptional[] =
		{
			{ U"has_value", U"bool", true },
			{ U"value", U"T&", true },
			{ U"value_or", U"T", true },
			{ U"reset", U"void", true },
			{ U"emplace", U"T&", true },
			{ U"transform", U"std::optional", true },
		};

		constexpr MemberSpec kExpected[] =
		{
			{ U"has_value", U"bool", true },
			{ U"value", U"T&", true },
			{ U"error", U"E&", true },
			{ U"value_or", U"T", true },
		};

		constexpr MemberSpec kUniquePtr[] =
		{
			{ U"get", U"T*", true },
			{ U"reset", U"void", true },
			{ U"release", U"T*", true },
			{ U"swap", U"void", true },
		};

		constexpr MemberSpec kSharedPtr[] =
		{
			{ U"get", U"T*", true },
			{ U"reset", U"void", true },
			{ U"use_count", U"long", true },
			{ U"unique", U"bool", true },
			{ U"swap", U"void", true },
		};

		constexpr MemberSpec kWeakPtr[] =
		{
			{ U"lock", U"std::shared_ptr", true },
			{ U"reset", U"void", true },
			{ U"use_count", U"long", true },
			{ U"expired", U"bool", true },
		};

		constexpr MemberSpec kFunction[] =
		{
			{ U"target", U"void*", true },
		};

		constexpr MemberSpec kSpan[] =
		{
			{ U"size", U"size_t", true },
			{ U"size_bytes", U"size_t", true },
			{ U"empty", U"bool", true },
			{ U"data", U"T*", true },
			{ U"begin", U"iterator", true },
			{ U"end", U"iterator", true },
			{ U"front", U"T&", true },
			{ U"back", U"T&", true },
			{ U"subspan", U"std::span", true },
			{ U"first", U"std::span", true },
			{ U"last", U"std::span", true },
		};

		constexpr MemberSpec kOstream[] =
		{
			{ U"write", U"std::ostream&", true },
			{ U"put", U"std::ostream&", true },
			{ U"flush", U"std::ostream&", true },
		};

		constexpr MemberSpec kIstream[] =
		{
			{ U"get", U"int", true },
			{ U"getline", U"std::istream&", true },
			{ U"read", U"std::istream&", true },
			{ U"ignore", U"std::istream&", true },
		};

		constexpr MemberSpec kException[] =
		{
			{ U"what", U"const char*", true },
		};

		constexpr MemberSpec kPath[] =
		{
			{ U"string", U"std::string", true },
			{ U"filename", U"std::filesystem::path", true },
			{ U"extension", U"std::filesystem::path", true },
			{ U"stem", U"std::filesystem::path", true },
			{ U"parent_path", U"std::filesystem::path", true },
			{ U"exists", U"bool", true },
			{ U"empty", U"bool", true },
			{ U"replace_extension", U"std::filesystem::path&", true },
		};

		constexpr MemberSpec kThread[] =
		{
			{ U"join", U"void", true },
			{ U"detach", U"void", true },
			{ U"joinable", U"bool", true },
			{ U"get_id", U"std::thread::id", true },
		};

		constexpr MemberSpec kMutex[] =
		{
			{ U"lock", U"void", true },
			{ U"unlock", U"void", true },
			{ U"try_lock", U"bool", true },
		};

		constexpr TypeSpec kTypes[] =
		{
			{ U"string", U"", CppDeclKind::Class, kString, std::size(kString) },
			{ U"wstring", U"", CppDeclKind::Class, kString, std::size(kString) },
			{ U"u32string", U"", CppDeclKind::Class, kString, std::size(kString) },
			{ U"string_view", U"", CppDeclKind::Class, kStringView, std::size(kStringView) },
			{ U"vector", U"", CppDeclKind::Class, kVector, std::size(kVector) },
			{ U"array", U"", CppDeclKind::Class, kArray, std::size(kArray) },
			{ U"deque", U"", CppDeclKind::Class, kDeque, std::size(kDeque) },
			{ U"map", U"", CppDeclKind::Class, kMap, std::size(kMap) },
			{ U"unordered_map", U"", CppDeclKind::Class, kMap, std::size(kMap) },
			{ U"multimap", U"", CppDeclKind::Class, kMap, std::size(kMap) },
			{ U"set", U"", CppDeclKind::Class, kSet, std::size(kSet) },
			{ U"unordered_set", U"", CppDeclKind::Class, kSet, std::size(kSet) },
			{ U"multiset", U"", CppDeclKind::Class, kSet, std::size(kSet) },
			{ U"pair", U"", CppDeclKind::Struct, kPair, std::size(kPair) },
			{ U"optional", U"", CppDeclKind::Class, kOptional, std::size(kOptional) },
			{ U"expected", U"", CppDeclKind::Class, kExpected, std::size(kExpected) },
			{ U"unique_ptr", U"", CppDeclKind::Class, kUniquePtr, std::size(kUniquePtr) },
			{ U"shared_ptr", U"", CppDeclKind::Class, kSharedPtr, std::size(kSharedPtr) },
			{ U"weak_ptr", U"", CppDeclKind::Class, kWeakPtr, std::size(kWeakPtr) },
			{ U"function", U"", CppDeclKind::Class, kFunction, std::size(kFunction) },
			{ U"span", U"", CppDeclKind::Class, kSpan, std::size(kSpan) },
			{ U"ostream", U"", CppDeclKind::Class, kOstream, std::size(kOstream) },
			{ U"ostringstream", U"std::ostream", CppDeclKind::Class, kOstream, std::size(kOstream) },
			{ U"istream", U"", CppDeclKind::Class, kIstream, std::size(kIstream) },
			{ U"istringstream", U"std::istream", CppDeclKind::Class, kIstream, std::size(kIstream) },
			{ U"exception", U"", CppDeclKind::Class, kException, std::size(kException) },
			{ U"runtime_error", U"std::exception", CppDeclKind::Class, kException, std::size(kException) },
			{ U"logic_error", U"std::exception", CppDeclKind::Class, kException, std::size(kException) },
			{ U"invalid_argument", U"std::logic_error", CppDeclKind::Class, kException, std::size(kException) },
			{ U"out_of_range", U"std::logic_error", CppDeclKind::Class, kException, std::size(kException) },
			{ U"thread", U"", CppDeclKind::Class, kThread, std::size(kThread) },
			{ U"mutex", U"", CppDeclKind::Class, kMutex, std::size(kMutex) },
			{ U"recursive_mutex", U"", CppDeclKind::Class, kMutex, std::size(kMutex) },
		};

		struct FreeSpec
		{
			const char32_t*	name;
			const char32_t*	signature;
		};

		constexpr FreeSpec kFree[] =
		{
			{ U"move", U"(T&&)" },
			{ U"forward", U"(T&&)" },
			{ U"swap", U"(T&, T&)" },
			{ U"make_unique", U"(Args...)" },
			{ U"make_shared", U"(Args...)" },
			{ U"make_pair", U"(T1, T2)" },
			{ U"make_optional", U"(T)" },
			{ U"to_string", U"(int)" },
			{ U"stoi", U"(const std::string&)" },
			{ U"stol", U"(const std::string&)" },
			{ U"stod", U"(const std::string&)" },
			{ U"min", U"(T, T)" },
			{ U"max", U"(T, T)" },
			{ U"clamp", U"(T, T, T)" },
			{ U"sort", U"(It, It)" },
			{ U"stable_sort", U"(It, It)" },
			{ U"find", U"(It, It, T)" },
			{ U"count", U"(It, It, T)" },
			{ U"any_of", U"(It, It, F)" },
			{ U"all_of", U"(It, It, F)" },
			{ U"none_of", U"(It, It, F)" },
			{ U"transform", U"(It, It, Out, F)" },
			{ U"accumulate", U"(It, It, T)" },
			{ U"begin", U"(C&)" },
			{ U"end", U"(C&)" },
			{ U"size", U"(C&)" },
			{ U"get", U"(T&)" },
			{ U"holds_alternative", U"(V&)" },
			{ U"getline", U"(std::istream&, std::string&)" },
		};

		struct GlobalSpec
		{
			const char32_t*	name;
			const char32_t*	type;
		};

		constexpr GlobalSpec kGlobals[] =
		{
			{ U"cout", U"std::ostream" },
			{ U"cerr", U"std::ostream" },
			{ U"clog", U"std::ostream" },
			{ U"cin", U"std::istream" },
		};

		Language::Definition MakeDef(const std::u32string& parentUsr, const std::u32string& parentName, char32_t sigil,
			std::u32string_view name, uint8_t kind, std::u32string_view typeText, bool isScope)
		{
			Language::Definition d;
			d.usr = UsrAppend(parentUsr, sigil, name);
			d.parentUsr = parentUsr;
			d.typeText.assign(typeText.begin(), typeText.end());

			if (parentName.empty())
				d.qualifiedName.assign(name.begin(), name.end());
			else
			{
				d.qualifiedName = parentName;
				d.qualifiedName.append(U"::");
				d.qualifiedName.append(name.begin(), name.end());
			}

			d.kind = kind;
			d.flags = 0;
			d.isScope = isScope;
			d.file = Language::FileId{};
			d.offset = 0;
			d.line = 0;
			d.column = 0;

			return d;
		}

		std::vector<Language::Definition> Build()
		{
			std::vector<Language::Definition> out;

			const std::u32string root = UsrRoot(LangId::Cpp);
			const std::u32string stdUsr = UsrAppend(root, UsrSigil::Namespace, U"std");
			const std::u32string stdName = U"std";

			out.push_back(MakeDef(root, {}, UsrSigil::Namespace, U"std", static_cast<uint8_t>(CppDeclKind::Namespace), {}, false));

			for (const auto& t : kTypes)
			{
				out.push_back(MakeDef(stdUsr, stdName, UsrSigil::Type, t.name, static_cast<uint8_t>(t.kind), {}, true));

				const std::u32string typeUsr = UsrAppend(stdUsr, UsrSigil::Type, t.name);
				const std::u32string typeName = stdName + U"::" + t.name;

				if (t.base && t.base[0] != 0)
					out.back().bases.emplace_back(t.base);

				for (std::size_t i = 0; i < t.count; ++i)
				{
					const MemberSpec& m = t.members[i];
					const char32_t sigil = m.isFunction ? UsrSigil::Function : UsrSigil::Variable;
					const CppDeclKind kind = m.isFunction ? CppDeclKind::Method : CppDeclKind::Field;

					out.push_back(MakeDef(typeUsr, typeName, sigil, m.name, static_cast<uint8_t>(kind), m.type, false));
				}
			}

			for (const auto& f : kFree)
			{
				Language::Definition d = MakeDef(stdUsr, stdName, UsrSigil::Function, f.name, static_cast<uint8_t>(CppDeclKind::Function), {}, false);
				d.signature = f.signature;
				out.push_back(std::move(d));
			}

			for (const auto& g : kGlobals)
			{
				Language::Definition d = MakeDef(stdUsr, stdName, UsrSigil::Variable, g.name, static_cast<uint8_t>(CppDeclKind::Variable), g.type, false);
				out.push_back(std::move(d));
			}

			const std::u32string fsUsr = UsrAppend(stdUsr, UsrSigil::Namespace, U"filesystem");
			const std::u32string fsName = stdName + U"::filesystem";

			out.push_back(MakeDef(stdUsr, stdName, UsrSigil::Namespace, U"filesystem", static_cast<uint8_t>(CppDeclKind::Namespace), {}, false));
			out.push_back(MakeDef(fsUsr, fsName, UsrSigil::Type, U"path", static_cast<uint8_t>(CppDeclKind::Class), {}, true));

			const std::u32string pathUsr = UsrAppend(fsUsr, UsrSigil::Type, U"path");
			const std::u32string pathName = fsName + U"::path";

			for (std::size_t i = 0; i < std::size(kPath); ++i)
			{
				const MemberSpec& m = kPath[i];
				const char32_t sigil = m.isFunction ? UsrSigil::Function : UsrSigil::Variable;
				const CppDeclKind kind = m.isFunction ? CppDeclKind::Method : CppDeclKind::Field;

				out.push_back(MakeDef(pathUsr, pathName, sigil, m.name, static_cast<uint8_t>(kind), m.type, false));
			}

			return out;
		}
	}

	const std::vector<Language::Definition>& StdDefinitions()
	{
		static const std::vector<Language::Definition> s_Defs = Build();
		return s_Defs;
	}
}