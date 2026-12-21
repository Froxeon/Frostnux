#include "fxpch.h"
#include "StdLibrary.h"
#include "Frostnux/Language/Usr.h"

namespace Frostnux::Semantic
{
	namespace
	{
		using Language::UsrAppend;
		using Language::UsrRoot;
		namespace UsrSigil = Language::UsrSigil;
		using Language::LangId;
		using Language::SymbolKind;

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
			SymbolKind				kind;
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
			{ U"string", U"", SymbolKind::Type, kString, std::size(kString) },
			{ U"wstring", U"", SymbolKind::Type, kString, std::size(kString) },
			{ U"u32string", U"", SymbolKind::Type, kString, std::size(kString) },
			{ U"string_view", U"", SymbolKind::Type, kStringView, std::size(kStringView) },
			{ U"vector", U"", SymbolKind::Type, kVector, std::size(kVector) },
			{ U"array", U"", SymbolKind::Type, kArray, std::size(kArray) },
			{ U"deque", U"", SymbolKind::Type, kDeque, std::size(kDeque) },
			{ U"map", U"", SymbolKind::Type, kMap, std::size(kMap) },
			{ U"unordered_map", U"", SymbolKind::Type, kMap, std::size(kMap) },
			{ U"multimap", U"", SymbolKind::Type, kMap, std::size(kMap) },
			{ U"set", U"", SymbolKind::Type, kSet, std::size(kSet) },
			{ U"unordered_set", U"", SymbolKind::Type, kSet, std::size(kSet) },
			{ U"multiset", U"", SymbolKind::Type, kSet, std::size(kSet) },
			{ U"pair", U"", SymbolKind::Struct, kPair, std::size(kPair) },
			{ U"optional", U"", SymbolKind::Type, kOptional, std::size(kOptional) },
			{ U"expected", U"", SymbolKind::Type, kExpected, std::size(kExpected) },
			{ U"unique_ptr", U"", SymbolKind::Type, kUniquePtr, std::size(kUniquePtr) },
			{ U"shared_ptr", U"", SymbolKind::Type, kSharedPtr, std::size(kSharedPtr) },
			{ U"weak_ptr", U"", SymbolKind::Type, kWeakPtr, std::size(kWeakPtr) },
			{ U"function", U"", SymbolKind::Type, kFunction, std::size(kFunction) },
			{ U"span", U"", SymbolKind::Type, kSpan, std::size(kSpan) },
			{ U"ostream", U"", SymbolKind::Type, kOstream, std::size(kOstream) },
			{ U"ostringstream", U"std::ostream", SymbolKind::Type, kOstream, std::size(kOstream) },
			{ U"istream", U"", SymbolKind::Type, kIstream, std::size(kIstream) },
			{ U"istringstream", U"std::istream", SymbolKind::Type, kIstream, std::size(kIstream) },
			{ U"exception", U"", SymbolKind::Type, kException, std::size(kException) },
			{ U"runtime_error", U"std::exception", SymbolKind::Type, kException, std::size(kException) },
			{ U"logic_error", U"std::exception", SymbolKind::Type, kException, std::size(kException) },
			{ U"invalid_argument", U"std::logic_error", SymbolKind::Type, kException, std::size(kException) },
			{ U"out_of_range", U"std::logic_error", SymbolKind::Type, kException, std::size(kException) },
			{ U"thread", U"", SymbolKind::Type, kThread, std::size(kThread) },
			{ U"mutex", U"", SymbolKind::Type, kMutex, std::size(kMutex) },
			{ U"recursive_mutex", U"", SymbolKind::Type, kMutex, std::size(kMutex) },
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
			std::u32string_view name, SymbolKind kind, std::u32string_view typeText, bool isScope)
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

			out.push_back(MakeDef(root, {}, UsrSigil::Namespace, U"std", SymbolKind::Namespace, {}, false));

			for (const auto& t : kTypes)
			{
				out.push_back(MakeDef(stdUsr, stdName, UsrSigil::Type, t.name, t.kind, {}, true));

				const std::u32string typeUsr = UsrAppend(stdUsr, UsrSigil::Type, t.name);
				const std::u32string typeName = stdName + U"::" + t.name;

				if (t.base && t.base[0] != 0)
					out.back().bases.emplace_back(t.base);

				for (std::size_t i = 0; i < t.count; ++i)
				{
					const MemberSpec& m = t.members[i];
					const char32_t sigil = m.isFunction ? UsrSigil::Function : UsrSigil::Variable;
					const SymbolKind kind = m.isFunction ? SymbolKind::Method : SymbolKind::Field;

					out.push_back(MakeDef(typeUsr, typeName, sigil, m.name, kind, m.type, false));
				}
			}

			for (const auto& f : kFree)
			{
				Language::Definition d = MakeDef(stdUsr, stdName, UsrSigil::Function, f.name, SymbolKind::Function, {}, false);
				d.signature = f.signature;
				out.push_back(std::move(d));
			}

			for (const auto& g : kGlobals)
			{
				Language::Definition d = MakeDef(stdUsr, stdName, UsrSigil::Variable, g.name, SymbolKind::Variable, g.type, false);
				out.push_back(std::move(d));
			}

			const std::u32string fsUsr = UsrAppend(stdUsr, UsrSigil::Namespace, U"filesystem");
			const std::u32string fsName = stdName + U"::filesystem";

			out.push_back(MakeDef(stdUsr, stdName, UsrSigil::Namespace, U"filesystem", SymbolKind::Namespace, {}, false));
			out.push_back(MakeDef(fsUsr, fsName, UsrSigil::Type, U"path", SymbolKind::Type, {}, true));

			const std::u32string pathUsr = UsrAppend(fsUsr, UsrSigil::Type, U"path");
			const std::u32string pathName = fsName + U"::path";

			for (std::size_t i = 0; i < std::size(kPath); ++i)
			{
				const MemberSpec& m = kPath[i];
				const char32_t sigil = m.isFunction ? UsrSigil::Function : UsrSigil::Variable;
				const SymbolKind kind = m.isFunction ? SymbolKind::Method : SymbolKind::Field;

				out.push_back(MakeDef(pathUsr, pathName, sigil, m.name, kind, m.type, false));
			}

			return out;
		}
	struct PyMemberSpec
		{
			const char32_t*	name;
			const char32_t*	type;
			bool			isFunction;
		};

		struct PyModuleSpec
		{
			const char32_t*			module;
			const PyMemberSpec*		members;
			std::size_t				count;
		};

		struct PyTypeSpec
		{
			const char32_t*			module;
			const char32_t*			name;
			const PyMemberSpec*		members;
			std::size_t				count;
		};

		constexpr PyMemberSpec kPyOs[] =
		{
			{ U"getcwd", U"str", true },
			{ U"chdir", U"None", true },
			{ U"listdir", U"list", true },
			{ U"mkdir", U"None", true },
			{ U"makedirs", U"None", true },
			{ U"remove", U"None", true },
			{ U"rmdir", U"None", true },
			{ U"rename", U"None", true },
			{ U"replace", U"None", true },
			{ U"stat", U"stat_result", true },
			{ U"walk", U"iterator", true },
			{ U"getenv", U"str", true },
			{ U"putenv", U"None", true },
			{ U"system", U"int", true },
			{ U"urandom", U"bytes", true },
			{ U"getpid", U"int", true },
			{ U"cpu_count", U"int", true },
			{ U"sep", U"str", false },
			{ U"linesep", U"str", false },
			{ U"curdir", U"str", false },
			{ U"pardir", U"str", false },
			{ U"environ", U"dict", false },
			{ U"name", U"str", false },
		};

		constexpr PyMemberSpec kPyOsPath[] =
		{
			{ U"join", U"str", true },
			{ U"exists", U"bool", true },
			{ U"isfile", U"bool", true },
			{ U"isdir", U"bool", true },
			{ U"islink", U"bool", true },
			{ U"isabs", U"bool", true },
			{ U"basename", U"str", true },
			{ U"dirname", U"str", true },
			{ U"abspath", U"str", true },
			{ U"splitext", U"tuple", true },
			{ U"split", U"tuple", true },
			{ U"normpath", U"str", true },
			{ U"relpath", U"str", true },
			{ U"realpath", U"str", true },
			{ U"expanduser", U"str", true },
			{ U"commonpath", U"str", true },
			{ U"getsize", U"int", true },
			{ U"getmtime", U"float", true },
		};

		constexpr PyMemberSpec kPySys[] =
		{
			{ U"exit", U"None", true },
			{ U"getdefaultencoding", U"str", true },
			{ U"getrecursionlimit", U"int", true },
			{ U"setrecursionlimit", U"None", true },
			{ U"argv", U"list", false },
			{ U"path", U"list", false },
			{ U"version", U"str", false },
			{ U"version_info", U"tuple", false },
			{ U"platform", U"str", false },
			{ U"stdout", U"object", false },
			{ U"stderr", U"object", false },
			{ U"stdin", U"object", false },
			{ U"modules", U"dict", false },
			{ U"maxsize", U"int", false },
			{ U"byteorder", U"str", false },
			{ U"executable", U"str", false },
			{ U"prefix", U"str", false },
		};

		constexpr PyMemberSpec kPyMath[] =
		{
			{ U"sqrt", U"float", true },
			{ U"floor", U"int", true },
			{ U"ceil", U"int", true },
			{ U"pow", U"float", true },
			{ U"fabs", U"float", true },
			{ U"factorial", U"int", true },
			{ U"gcd", U"int", true },
			{ U"comb", U"int", true },
			{ U"perm", U"int", true },
			{ U"isclose", U"bool", true },
			{ U"sin", U"float", true },
			{ U"cos", U"float", true },
			{ U"tan", U"float", true },
			{ U"log", U"float", true },
			{ U"log2", U"float", true },
			{ U"log10", U"float", true },
			{ U"exp", U"float", true },
			{ U"hypot", U"float", true },
			{ U"fmod", U"float", true },
			{ U"degrees", U"float", true },
			{ U"radians", U"float", true },
			{ U"copysign", U"float", true },
			{ U"trunc", U"int", true },
			{ U"pi", U"float", false },
			{ U"e", U"float", false },
			{ U"tau", U"float", false },
			{ U"inf", U"float", false },
			{ U"nan", U"float", false },
		};

		constexpr PyMemberSpec kPyJson[] =
		{
			{ U"loads", U"object", true },
			{ U"dumps", U"str", true },
			{ U"load", U"object", true },
			{ U"dump", U"None", true },
		};

		constexpr PyMemberSpec kPyTime[] =
		{
			{ U"time", U"float", true },
			{ U"sleep", U"None", true },
			{ U"perf_counter", U"float", true },
			{ U"monotonic", U"float", true },
			{ U"process_time", U"float", true },
			{ U"strftime", U"str", true },
			{ U"strptime", U"struct_time", true },
			{ U"localtime", U"struct_time", true },
			{ U"gmtime", U"struct_time", true },
			{ U"mktime", U"float", true },
			{ U"ctime", U"str", true },
		};

		constexpr PyMemberSpec kPyRandom[] =
		{
			{ U"random", U"float", true },
			{ U"randint", U"int", true },
			{ U"randrange", U"int", true },
			{ U"getrandbits", U"int", true },
			{ U"choice", U"object", true },
			{ U"choices", U"list", true },
			{ U"shuffle", U"None", true },
			{ U"sample", U"list", true },
			{ U"uniform", U"float", true },
			{ U"seed", U"None", true },
		};

		constexpr PyMemberSpec kPyRe[] =
		{
			{ U"match", U"Match", true },
			{ U"search", U"Match", true },
			{ U"fullmatch", U"Match", true },
			{ U"findall", U"list", true },
			{ U"finditer", U"iterator", true },
			{ U"sub", U"str", true },
			{ U"subn", U"tuple", true },
			{ U"split", U"list", true },
			{ U"compile", U"Pattern", true },
			{ U"escape", U"str", true },
			{ U"purge", U"None", true },
			{ U"IGNORECASE", U"int", false },
			{ U"MULTILINE", U"int", false },
			{ U"DOTALL", U"int", false },
			{ U"VERBOSE", U"int", false },
			{ U"ASCII", U"int", false },
		};

		constexpr PyMemberSpec kPyCollections[] =
		{
			{ U"namedtuple", U"type", true },
		};

		constexpr PyMemberSpec kPyItertools[] =
		{
			{ U"chain", U"iterator", true },
			{ U"product", U"iterator", true },
			{ U"permutations", U"iterator", true },
			{ U"combinations", U"iterator", true },
			{ U"count", U"iterator", true },
			{ U"islice", U"iterator", true },
			{ U"repeat", U"iterator", true },
			{ U"cycle", U"iterator", true },
			{ U"groupby", U"iterator", true },
			{ U"accumulate", U"iterator", true },
			{ U"tee", U"tuple", true },
			{ U"zip_longest", U"iterator", true },
		};

		constexpr PyMemberSpec kPyFunctools[] =
		{
			{ U"reduce", U"object", true },
			{ U"partial", U"partial", true },
			{ U"lru_cache", U"callable", true },
			{ U"cache", U"callable", true },
			{ U"wraps", U"callable", true },
			{ U"cmp_to_key", U"callable", true },
			{ U"total_ordering", U"type", true },
		};

		constexpr PyMemberSpec kPyTyping[] =
		{
			{ U"Optional", U"type", true },
			{ U"List", U"type", true },
			{ U"Dict", U"type", true },
			{ U"Set", U"type", true },
			{ U"Tuple", U"type", true },
			{ U"Union", U"type", true },
			{ U"Callable", U"type", true },
			{ U"Iterable", U"type", true },
			{ U"Iterator", U"type", true },
			{ U"Sequence", U"type", true },
			{ U"Mapping", U"type", true },
			{ U"TypeVar", U"type", true },
			{ U"Protocol", U"type", true },
			{ U"cast", U"object", true },
			{ U"overload", U"callable", true },
			{ U"Any", U"type", false },
			{ U"Final", U"type", false },
		};

		constexpr PyMemberSpec kPySubprocess[] =
		{
			{ U"run", U"CompletedProcess", true },
			{ U"call", U"int", true },
			{ U"check_call", U"int", true },
			{ U"check_output", U"bytes", true },
			{ U"PIPE", U"int", false },
			{ U"STDOUT", U"int", false },
			{ U"DEVNULL", U"int", false },
		};

		constexpr PyMemberSpec kPyThreading[] =
		{
			{ U"current_thread", U"Thread", true },
			{ U"active_count", U"int", true },
		};

		constexpr PyMemberSpec kPyIo[] =
		{
			{ U"open", U"TextIOWrapper", true },
		};

		constexpr PyMemberSpec kPyShutil[] =
		{
			{ U"copy", U"str", true },
			{ U"copy2", U"str", true },
			{ U"copyfile", U"str", true },
			{ U"copytree", U"str", true },
			{ U"move", U"str", true },
			{ U"rmtree", U"None", true },
			{ U"disk_usage", U"tuple", true },
			{ U"which", U"str", true },
		};

		constexpr PyMemberSpec kPyGlob[] =
		{
			{ U"glob", U"list", true },
			{ U"iglob", U"iterator", true },
			{ U"escape", U"str", true },
			{ U"has_magic", U"bool", true },
		};

		constexpr PyMemberSpec kPyCsv[] =
		{
			{ U"reader", U"iterator", true },
			{ U"writer", U"object", true },
		};

		constexpr PyMemberSpec kPyArgparse[] =
		{
			{ U"Namespace", U"type", false },
			{ U"ArgumentTypeError", U"type", false },
		};

		constexpr PyMemberSpec kPyLogging[] =
		{
			{ U"getLogger", U"Logger", true },
			{ U"basicConfig", U"None", true },
			{ U"debug", U"None", true },
			{ U"info", U"None", true },
			{ U"warning", U"None", true },
			{ U"error", U"None", true },
			{ U"critical", U"None", true },
			{ U"exception", U"None", true },
			{ U"DEBUG", U"int", false },
			{ U"INFO", U"int", false },
			{ U"WARNING", U"int", false },
			{ U"ERROR", U"int", false },
			{ U"CRITICAL", U"int", false },
		};

		constexpr PyMemberSpec kPyString[] =
		{
			{ U"capwords", U"str", true },
			{ U"ascii_letters", U"str", false },
			{ U"ascii_lowercase", U"str", false },
			{ U"ascii_uppercase", U"str", false },
			{ U"digits", U"str", false },
			{ U"hexdigits", U"str", false },
			{ U"punctuation", U"str", false },
			{ U"whitespace", U"str", false },
			{ U"printable", U"str", false },
		};

		constexpr PyMemberSpec kPyHeapq[] =
		{
			{ U"heappush", U"None", true },
			{ U"heappop", U"object", true },
			{ U"heapify", U"None", true },
			{ U"heappushpop", U"object", true },
			{ U"heapreplace", U"object", true },
			{ U"nlargest", U"list", true },
			{ U"nsmallest", U"list", true },
		};

		constexpr PyMemberSpec kPyStatistics[] =
		{
			{ U"mean", U"float", true },
			{ U"fmean", U"float", true },
			{ U"median", U"float", true },
			{ U"mode", U"object", true },
			{ U"stdev", U"float", true },
			{ U"variance", U"float", true },
			{ U"pstdev", U"float", true },
			{ U"pvariance", U"float", true },
		};

		constexpr PyMemberSpec kPyHashlib[] =
		{
			{ U"md5", U"hash", true },
			{ U"sha1", U"hash", true },
			{ U"sha256", U"hash", true },
			{ U"new", U"hash", true },
		};

		constexpr PyMemberSpec kPyBase64[] =
		{
			{ U"b64encode", U"bytes", true },
			{ U"b64decode", U"bytes", true },
			{ U"urlsafe_b64encode", U"bytes", true },
			{ U"urlsafe_b64decode", U"bytes", true },
		};

		constexpr PyMemberSpec kPyTraceback[] =
		{
			{ U"print_exc", U"None", true },
			{ U"format_exc", U"str", true },
			{ U"print_stack", U"None", true },
		};

		constexpr PyMemberSpec kPyPathlibPath[] =
		{
			{ U"exists", U"bool", true },
			{ U"is_file", U"bool", true },
			{ U"is_dir", U"bool", true },
			{ U"read_text", U"str", true },
			{ U"write_text", U"int", true },
			{ U"read_bytes", U"bytes", true },
			{ U"write_bytes", U"int", true },
			{ U"mkdir", U"None", true },
			{ U"touch", U"None", true },
			{ U"unlink", U"None", true },
			{ U"glob", U"iterator", true },
			{ U"rglob", U"iterator", true },
			{ U"iterdir", U"iterator", true },
			{ U"resolve", U"Path", true },
			{ U"absolute", U"Path", true },
			{ U"joinpath", U"Path", true },
			{ U"with_suffix", U"Path", true },
			{ U"with_name", U"Path", true },
			{ U"open", U"TextIOWrapper", true },
			{ U"stat", U"stat_result", true },
			{ U"rename", U"Path", true },
			{ U"relative_to", U"Path", true },
			{ U"as_posix", U"str", true },
			{ U"name", U"str", false },
			{ U"stem", U"str", false },
			{ U"suffix", U"str", false },
			{ U"parts", U"tuple", false },
			{ U"parent", U"Path", false },
		};

		constexpr PyModuleSpec kPyModules[] =
		{
			{ U"os", kPyOs, std::size(kPyOs) },
			{ U"os.path", kPyOsPath, std::size(kPyOsPath) },
			{ U"sys", kPySys, std::size(kPySys) },
			{ U"math", kPyMath, std::size(kPyMath) },
			{ U"json", kPyJson, std::size(kPyJson) },
			{ U"time", kPyTime, std::size(kPyTime) },
			{ U"random", kPyRandom, std::size(kPyRandom) },
			{ U"re", kPyRe, std::size(kPyRe) },
			{ U"collections", kPyCollections, std::size(kPyCollections) },
			{ U"itertools", kPyItertools, std::size(kPyItertools) },
			{ U"functools", kPyFunctools, std::size(kPyFunctools) },
			{ U"typing", kPyTyping, std::size(kPyTyping) },
			{ U"subprocess", kPySubprocess, std::size(kPySubprocess) },
			{ U"threading", kPyThreading, std::size(kPyThreading) },
			{ U"io", kPyIo, std::size(kPyIo) },
			{ U"shutil", kPyShutil, std::size(kPyShutil) },
			{ U"glob", kPyGlob, std::size(kPyGlob) },
			{ U"csv", kPyCsv, std::size(kPyCsv) },
			{ U"argparse", kPyArgparse, std::size(kPyArgparse) },
			{ U"logging", kPyLogging, std::size(kPyLogging) },
			{ U"string", kPyString, std::size(kPyString) },
			{ U"heapq", kPyHeapq, std::size(kPyHeapq) },
			{ U"statistics", kPyStatistics, std::size(kPyStatistics) },
			{ U"hashlib", kPyHashlib, std::size(kPyHashlib) },
			{ U"base64", kPyBase64, std::size(kPyBase64) },
			{ U"traceback", kPyTraceback, std::size(kPyTraceback) },
		};

		constexpr PyModuleSpec kPyExtraModules[] =
		{
			{ U"pathlib", nullptr, 0 },
		};

		constexpr PyTypeSpec kPyTypes[] =
		{
			{ U"pathlib", U"Path", kPyPathlibPath, std::size(kPyPathlibPath) },
			{ U"pathlib", U"PosixPath", kPyPathlibPath, std::size(kPyPathlibPath) },
			{ U"pathlib", U"PurePath", kPyPathlibPath, std::size(kPyPathlibPath) },
		};

		std::u32string EnsurePyModule(std::vector<Language::Definition>& out, std::unordered_map<std::u32string, std::u32string>& cache, std::u32string_view dotted)
		{
			const std::u32string key(dotted);
			const auto found = cache.find(key);

			if (found != cache.end())
				return found->second;

			std::u32string parentUsr = UsrRoot(LangId::Python);
			std::u32string_view leaf = dotted;
			const std::size_t dot = dotted.rfind(U'.');

			if (dot != std::u32string_view::npos)
			{
				parentUsr = EnsurePyModule(out, cache, dotted.substr(0, dot));
				leaf = dotted.substr(dot + 1);
			}

			Language::Definition m;
			m.usr = UsrAppend(parentUsr, UsrSigil::Namespace, leaf);
			m.parentUsr = parentUsr;
			m.qualifiedName = key;
			m.typeText = key;
			m.kind = SymbolKind::Module;
			m.isScope = true;

			const std::u32string usr = m.usr;
			out.push_back(std::move(m));
			cache.emplace(key, usr);

			return usr;
		}

		void AddPyMembers(std::vector<Language::Definition>& out, const std::u32string& ownerUsr, std::u32string_view ownerQual,
			SymbolKind functionKind, const PyMemberSpec* members, std::size_t count)
		{
			for (std::size_t i = 0; i < count; ++i)
			{
				const PyMemberSpec& m = members[i];
				const char32_t sigil = m.isFunction ? UsrSigil::Function : UsrSigil::Variable;

				Language::Definition d;
				d.usr = UsrAppend(ownerUsr, sigil, m.name);
				d.parentUsr = ownerUsr;
				d.qualifiedName = std::u32string(ownerQual) + U"." + m.name;
				d.typeText = m.type;
				d.kind = m.isFunction ? functionKind : SymbolKind::Variable;
				out.push_back(std::move(d));
			}
		}

		std::vector<Language::Definition> BuildPy()
		{
			std::vector<Language::Definition> out;
			std::unordered_map<std::u32string, std::u32string> cache;

			const auto seedModule = [&out, &cache](const PyModuleSpec& spec)
			{
				const std::u32string usr = EnsurePyModule(out, cache, spec.module);

				if (spec.members != nullptr && spec.count > 0)
					AddPyMembers(out, usr, spec.module, SymbolKind::Function, spec.members, spec.count);
			};

			for (const auto& spec : kPyModules)
				seedModule(spec);

			for (const auto& spec : kPyExtraModules)
				seedModule(spec);

			for (const auto& t : kPyTypes)
			{
				const std::u32string moduleUsr = EnsurePyModule(out, cache, t.module);
				const std::u32string qual = std::u32string(t.module) + U"." + t.name;

				Language::Definition d;
				d.usr = UsrAppend(moduleUsr, UsrSigil::Type, t.name);
				d.parentUsr = moduleUsr;
				d.qualifiedName = qual;
				d.typeText = qual;
				d.kind = SymbolKind::Type;
				d.isScope = true;

				const std::u32string typeUsr = d.usr;
				out.push_back(std::move(d));

				AddPyMembers(out, typeUsr, qual, SymbolKind::Method, t.members, t.count);
			}

			return out;
		}
	}

	const std::vector<Language::Definition>& StdDefinitions()
	{
		static const std::vector<Language::Definition> s_Defs = Build();
		return s_Defs;
	}

	const std::vector<Language::Definition>& PyStdDefinitions()
	{
		static const std::vector<Language::Definition> s_Defs = BuildPy();
		return s_Defs;
	}
}