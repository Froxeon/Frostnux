#include "fxpch.h"
#include "Completion.h"
#include "Frostnux/Semantic/ScopeResolver.h"
#include <algorithm>
#include <unordered_set>

namespace Frostnux {

	bool CompletionEngine::isIdentifierChar(char32_t c) noexcept
	{
		return Language::IsIdentifierChar(c);
	}

	const std::vector<std::u32string>& CompletionEngine::keywords(Language::LangId lang)
	{
		static const std::vector<std::u32string> cpp =
		{
			U"alignas", U"alignof", U"auto", U"bool", U"break", U"case",
			U"catch", U"char", U"char16_t", U"char32_t", U"char8_t",
			U"class", U"concept", U"const", U"consteval", U"constexpr",
			U"constinit", U"continue", U"co_await", U"co_return", U"co_yield",
			U"decltype", U"default", U"delete", U"do", U"double",
			U"else", U"enum", U"explicit", U"extern", U"false", U"float",
			U"for", U"friend", U"goto", U"if", U"inline", U"int", U"long",
			U"mutable", U"namespace", U"new", U"noexcept", U"nullptr",
			U"operator", U"override", U"private", U"protected", U"public",
			U"register", U"requires", U"return", U"short", U"signed",
			U"sizeof", U"static", U"static_assert", U"struct", U"switch",
			U"template", U"this", U"throw", U"true", U"try", U"typedef",
			U"typename", U"union", U"unsigned", U"using", U"virtual",
			U"void", U"volatile", U"wchar_t", U"while",
		};

		static const std::vector<std::u32string> python =
		{
			U"False", U"None", U"True", U"and", U"as", U"assert", U"async", U"await",
			U"break", U"class", U"continue", U"def", U"del", U"elif", U"else",
			U"except", U"finally", U"for", U"from", U"global", U"if", U"import",
			U"in", U"is", U"lambda", U"nonlocal", U"not", U"or", U"pass",
			U"raise", U"return", U"self", U"try", U"while", U"with", U"yield",
			U"bool", U"bytes", U"dict", U"float", U"int", U"list", U"object",
			U"set", U"str", U"super", U"tuple", U"type",
		};

		static const std::vector<std::u32string> none;

		switch (lang)
		{
		case Language::LangId::Cpp:		return cpp;
		case Language::LangId::Python:	return python;
		default:						return none;
		}
	}

	namespace {

		[[nodiscard]] bool startsWith(std::u32string_view s, std::u32string_view p)
		{
			if (p.empty()) return true;
			if (s.size() < p.size()) return false;
			return s.substr(0, p.size()) == p;
		}

		[[nodiscard]] bool alreadyContains(const std::vector<CompletionItem>& items,
			std::u32string_view name)
		{
			for (const auto& it : items)
				if (it.label == name) return true;
			return false;
		}

		[[nodiscard]] CompletionKind classifyKeyword(std::u32string_view w, Language::LangId lang)
		{
			if (lang == Language::LangId::Python)
			{
				static const std::unordered_set<std::u32string> pyCtrl =
				{
					U"if", U"elif", U"else", U"for", U"while", U"break", U"continue",
					U"return", U"yield", U"try", U"except", U"finally", U"raise",
					U"with", U"as", U"pass", U"assert", U"import", U"from",
					U"global", U"nonlocal", U"del", U"await", U"async"
				};
				static const std::unordered_set<std::u32string> pyType =
				{
					U"int", U"float", U"bool", U"str", U"bytes", U"list", U"dict",
					U"set", U"tuple", U"object", U"type", U"super"
				};

				std::u32string pyKey(w);
				if (pyCtrl.count(pyKey)) return CompletionKind::Control;
				if (pyType.count(pyKey)) return CompletionKind::Type;
				return CompletionKind::Keyword;
			}

			static const std::unordered_set<std::u32string> ctrl =
			{
				U"if", U"else", U"for", U"while", U"do", U"switch", U"case",
				U"default", U"break", U"continue", U"return", U"goto",
				U"try", U"catch", U"throw", U"co_await", U"co_return", U"co_yield"
			};
			static const std::unordered_set<std::u32string> type =
			{
				U"int", U"long", U"short", U"char", U"bool", U"float", U"double",
				U"void", U"wchar_t", U"char8_t", U"char16_t", U"char32_t",
				U"signed", U"unsigned", U"auto"
			};
			std::u32string key(w);
			if (ctrl.count(key)) return CompletionKind::Control;
			if (type.count(key)) return CompletionKind::Type;
			return CompletionKind::Keyword;
		}

		[[nodiscard]] CompletionKind toCompletionKind(SymbolKind k)
		{
			switch (k)
			{
			case SymbolKind::Namespace:	return CompletionKind::Namespace;
			case SymbolKind::Module:	return CompletionKind::Namespace;
			case SymbolKind::Type:		return CompletionKind::Class;
			case SymbolKind::Struct:	return CompletionKind::Struct;
			case SymbolKind::Enum:		return CompletionKind::Enum;
			case SymbolKind::Enumerator:return CompletionKind::EnumValue;
			case SymbolKind::Function:	return CompletionKind::Function;
			case SymbolKind::Method:	return CompletionKind::Function;
			case SymbolKind::Field:		return CompletionKind::Member;
			case SymbolKind::Variable:	return CompletionKind::Identifier;
			case SymbolKind::Alias:		return CompletionKind::Type;
			default:					return CompletionKind::Identifier;
			}
		}

		[[nodiscard]] const std::vector<std::u32string>& pythonBuiltinFunctions()
		{
			static const std::vector<std::u32string> items =
			{
				U"abs", U"all", U"any", U"ascii", U"bin", U"breakpoint", U"bytearray",
				U"callable", U"chr", U"classmethod", U"compile", U"complex", U"delattr",
				U"dir", U"divmod", U"enumerate", U"eval", U"exec", U"filter", U"format",
				U"frozenset", U"getattr", U"globals", U"hasattr", U"hash", U"help", U"hex",
				U"id", U"input", U"isinstance", U"issubclass", U"iter", U"len", U"locals",
				U"map", U"max", U"min", U"next", U"oct", U"open", U"ord", U"pow", U"print",
				U"property", U"range", U"repr", U"reversed", U"round", U"setattr", U"slice",
				U"sorted", U"staticmethod", U"sum", U"vars", U"zip",
			};

			return items;
		}

		[[nodiscard]] const std::vector<std::u32string>& pythonBuiltinTypes()
		{
			static const std::vector<std::u32string> items =
			{
				U"ArithmeticError", U"AssertionError", U"AttributeError", U"BaseException",
				U"Exception", U"FileNotFoundError", U"ImportError", U"IndexError", U"KeyError",
				U"KeyboardInterrupt", U"LookupError", U"MemoryError", U"NameError",
				U"NotImplementedError", U"OSError", U"OverflowError", U"PermissionError",
				U"RuntimeError", U"StopIteration", U"SyntaxError", U"TimeoutError",
				U"TypeError", U"UnboundLocalError", U"UnicodeDecodeError",
				U"UnicodeEncodeError", U"ValueError", U"ZeroDivisionError",
			};

			return items;
		}

		[[nodiscard]] int kindWeight(CompletionKind k)
		{
			switch (k)
			{
			case CompletionKind::Keyword:	return 5;
			case CompletionKind::Control:	return 4;
			case CompletionKind::Type:		return 3;
			case CompletionKind::Function:	return 2;
			case CompletionKind::Class:
			case CompletionKind::Struct:
			case CompletionKind::Enum:
			case CompletionKind::Namespace:	return 1;
			default:						return 0;
			}
		}

	}

	std::u32string CompletionEngine::extractPrefix(std::u32string_view line, int col)
	{
		if (col <= 0 || col > (int)line.size()) return {};
		int s = col;
		while (s > 0 && isIdentifierChar(line[s - 1])) --s;
		if (s == col) return {};
		return std::u32string(line.substr(s, col - s));
	}

	CompletionEngine::Context CompletionEngine::detectContext(std::u32string_view line, int prefixStart, int& qualifierEnd)
	{
		int p = prefixStart - 1;
		while (p >= 0 && (line[p] == U' ' || line[p] == U'\t')) --p;
		if (p < 0) { qualifierEnd = -1; return Context::Global; }

		if (line[p] == U':' && p > 0 && line[p - 1] == U':')
		{
			qualifierEnd = p - 1;
			return Context::Scope;
		}
		if (line[p] == U'>' && p > 0 && line[p - 1] == U'-')
		{
			qualifierEnd = p - 1;
			return Context::Member;
		}
		if (line[p] == U'.')
		{
			qualifierEnd = p;
			return Context::Member;
		}

		qualifierEnd = -1;
		return Context::Global;
	}

	std::u32string CompletionEngine::extractQualifier(std::u32string_view line, int endCol)
	{
		if (endCol <= 0) return {};
		int p = endCol - 1;
		while (p >= 0 && (line[p] == U' ' || line[p] == U'\t')) --p;
		if (p < 0) return {};

		const int end = p + 1;
		int start = p;

		while (start >= 0)
		{
			if (isIdentifierChar(line[start])) { --start; continue; }
			if (start >= 1 && line[start] == U':' && line[start - 1] == U':')
			{
				start -= 2;
				while (start >= 0 && (line[start] == U' ' || line[start] == U'\t'))
					--start;
				continue;
			}
			if (start >= 0 && line[start] == U'.')
			{
				--start;
				while (start >= 0 && (line[start] == U' ' || line[start] == U'\t'))
					--start;
				continue;
			}
			break;
		}

		if (start + 1 >= end) return {};
		return std::u32string(line.substr(start + 1, end - start - 1));
	}

	void CompletionEngine::sortItems(std::vector<CompletionItem>& items)
	{
		std::stable_sort(items.begin(), items.end(), [](const CompletionItem& a, const CompletionItem& b)
			{
				const int wa = kindWeight(a.kind);
				const int wb = kindWeight(b.kind);
				if (wa != wb) return wa > wb;

				if (a.label.size() != b.label.size())
					return a.label.size() < b.label.size();

				return a.label < b.label;
			});
	}

	CompletionResult CompletionEngine::complete(const TextBuffer& buf, const SymbolIndex& symbols, Position cursor, bool force, Language::LangId lang, const Semantic::IScopeResolver* resolver, std::string_view fromFile) const
	{
		CompletionResult result;

		if (cursor.line < 0 || cursor.line >= buf.lineCount()) return result;
		const auto line = buf.line(cursor.line);
		if (cursor.col < 0 || cursor.col >(int)line.size()) return result;

		std::u32string prefix = extractPrefix(line, cursor.col);

		int qualifierEnd = -1;
		const int prefixStart = cursor.col - (int)prefix.size();
		Context ctx = detectContext(line, prefixStart, qualifierEnd);

		if (!force && ctx == Context::Global && prefix.size() < 2)
			return result;

		if (ctx == Context::Global)
		{
			for (const auto& kw : keywords(lang))
			{
				if (!startsWith(kw, prefix)) continue;
				result.items.push_back({ kw, kw,{}, classifyKeyword(kw, lang) });
			}

			if (lang == Language::LangId::Python)
		{
			for (const auto& fn : pythonBuiltinFunctions())
			{
				if (!startsWith(fn, prefix)) continue;
				if (alreadyContains(result.items, fn)) continue;
				result.items.push_back({ fn, fn, {}, CompletionKind::Function });
			}

			for (const auto& tp : pythonBuiltinTypes())
			{
				if (!startsWith(tp, prefix)) continue;
				if (alreadyContains(result.items, tp)) continue;
				result.items.push_back({ tp, tp, {}, CompletionKind::Class });
			}
		}

		auto all = symbols.allSymbols();
			for (const auto* s : all)
			{
				if (!startsWith(s->name, prefix)) continue;
				if (alreadyContains(result.items, s->name)) continue;
				result.items.push_back({ s->name, s->name, std::u32string(symbols.typeNameOf(*s)), toCompletionKind(s->kind) });
			}
		}

		else
		{
			std::u32string qualifier = extractQualifier(line, qualifierEnd);
			if (qualifier.empty()) return result;

			int scopeId = -1;
			const SymbolIndex* owner = &symbols;
			std::u32string scopeType;

			auto findScopeAnywhere = [&](std::u32string_view typeName, const SymbolIndex*& outOwner) -> int
				{
					const int local = symbols.findScope(typeName);

					if (local >= 0)
					{
						outOwner = &symbols;
						return local;
					}

					if (resolver)
					{
						const Semantic::SymbolScopeRef ref = resolver->ResolveScope(typeName, fromFile);

						if (ref.valid())
						{
							outOwner = ref.owner.get();
							return ref.scope;
						}
					}

					return -1;
				};

			if (ctx == Context::Scope)
			{
				scopeId = symbols.findScope(qualifier);
			}
			else
			{
				std::vector<std::u32string_view> segments;
				std::size_t start = 0;
				const std::u32string_view whole(qualifier);

				for (std::size_t i = 0; i < whole.size(); ++i)
				{
					const bool atDot = whole[i] == U'.';
					const bool atSep = whole[i] == U':' && i + 1 < whole.size() && whole[i + 1] == U':';

					if (!atDot && !atSep)
						continue;

					segments.push_back(whole.substr(start, i - start));

					if (atSep)
						++i;

					start = i + 1;
				}

				segments.push_back(whole.substr(start));

				const SymbolIndex* curOwner = &symbols;
				const Symbol* current = segments.empty() || segments.front().empty()
					? nullptr
					: symbols.findSymbolNear(segments.front(), cursor.line, cursor.col);

				if (!current) return result;

				if (current->typeNameId < 0) return result;

				std::u32string type(curOwner->typeNameOf(*current));

				for (std::size_t i = 1; i < segments.size(); ++i)
				{
					const std::u32string seg(segments[i]);
					const std::u32string cand = type + U"." + seg;
					const SymbolIndex* candOwner = curOwner;
					const int candScope = findScopeAnywhere(cand, candOwner);

					if (candScope >= 0)
					{
						const SymbolKind candKind = candOwner->scopeKind(candScope);

						if (candKind == SymbolKind::Module || candKind == SymbolKind::Type)
						{
							type = cand;
							curOwner = candOwner;
							continue;
						}
					}

					const SymbolIndex* memberOwner = curOwner;
					const int memberScope = findScopeAnywhere(type, memberOwner);

					if (memberScope < 0 || !memberOwner) return result;

					const Symbol* next = memberOwner->findSymbol(memberScope, seg);

					if (!next)
					{
						for (const auto* s : memberOwner->symbolsInScope(memberScope))
						{
							if (s->name == seg)
							{
								next = s;
								break;
							}
						}
					}

					if (!next || next->typeNameId < 0) return result;

					type = std::u32string(memberOwner->typeNameOf(*next));
					curOwner = memberOwner;
				}

				owner = curOwner;
				scopeId = findScopeAnywhere(type, owner);
				scopeType = type;
			}

			if (scopeId < 0 || !owner) return result;

			const bool moduleScope = !scopeType.empty() && owner->scopeKind(scopeId) == SymbolKind::Module;

			if (moduleScope && resolver)
			{
				std::vector<Semantic::SymbolScopeRef> refs;
				resolver->ResolveScopeAll(scopeType, fromFile, refs);

				auto pushMembers = [&](const SymbolIndex* src, int scope)
					{
						if (!src || scope < 0) return;

						for (const auto* s : src->symbolsInScope(scope))
						{
							if (!startsWith(s->name, prefix)) continue;
							if (alreadyContains(result.items, s->name)) continue;
							result.items.push_back({ s->name, s->name, std::u32string(src->typeNameOf(*s)), toCompletionKind(s->kind) });
						}
					};

				pushMembers(owner, scopeId);

				for (const auto& ref : refs)
				{
					if (!ref.valid()) continue;

					pushMembers(ref.owner.get(), ref.scope);
				}
			}
			else
			{
				for (const auto* s : owner->symbolsInScope(scopeId))
				{
					if (!startsWith(s->name, prefix)) continue;
					if (alreadyContains(result.items, s->name)) continue;
					result.items.push_back({ s->name, s->name, std::u32string(owner->typeNameOf(*s)), toCompletionKind(s->kind) });
				}
			}
		}

		sortItems(result.items);

		constexpr size_t kMaxItems = 64;
		if (result.items.size() > kMaxItems) result.items.resize(kMaxItems);

		result.replaceStart = prefixStart;
		result.replaceEnd = cursor.col;
		result.valid = !result.items.empty();
		return result;
	}

}
