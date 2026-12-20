#include <fxpch.h>
#include "Frostnux/Language/Python/PythonFrontend.h"
#include "Frostnux/Language/Usr.h"

#include <algorithm>
#include <filesystem>
#include <unordered_set>
#include <string>
#include <vector>

namespace Frostnux::Language::Python
{
	namespace
	{
		[[nodiscard]] std::string AsciiOf(std::u32string_view s)
		{
			std::string out;
			out.reserve(s.size());

			for (char32_t c : s)
			{
				if (c < 0x80)
					out.push_back(static_cast<char>(c));
			}

			return out;
		}

		[[nodiscard]] std::string ModulePathOf(std::u32string_view module)
		{
			std::string rel;

			for (char32_t c : module)
			{
				if (c == U'.')
					rel.push_back('/');
				else if (c < 0x80)
					rel.push_back(static_cast<char>(c));
			}

			return rel;
		}

		void AddModuleFiles(const std::vector<std::string>& dirs, std::u32string_view module, std::vector<std::string>& out)
		{
			const std::string rel = ModulePathOf(module);

			if (rel.empty())
				return;

			for (const auto& dir : dirs)
			{
				const std::filesystem::path base(dir);

				const std::filesystem::path candidates[] = { base / (rel + ".py"), base / rel / "__init__.py" };

				for (const auto& candidate : candidates)
				{
					std::error_code existsEc;

					if (!std::filesystem::exists(candidate, existsEc) || existsEc)
						continue;

					std::error_code canonEc;
					const std::string generic = std::filesystem::weakly_canonical(candidate, canonEc).generic_string();

					if (canonEc || generic.empty())
						continue;

					if (std::find(out.begin(), out.end(), generic) == out.end())
						out.push_back(generic);
				}
			}
		}

		struct PyLineState
		{
			enum class Mode : uint8_t { Normal = 0, TripleSingle, TripleDouble };

			Mode mode = Mode::Normal;
		};

		constexpr uint8_t kPyStateKind = 2;

		[[nodiscard]] constexpr bool IsControlKw(std::u32string_view w) noexcept
		{
			return w == U"if" || w == U"elif" || w == U"else" || w == U"for" || w == U"while"
				|| w == U"break" || w == U"continue" || w == U"return" || w == U"yield"
				|| w == U"try" || w == U"except" || w == U"finally" || w == U"raise"
				|| w == U"with" || w == U"as" || w == U"pass" || w == U"assert"
				|| w == U"import" || w == U"from" || w == U"global" || w == U"nonlocal"
				|| w == U"del" || w == U"await" || w == U"async";
		}

		[[nodiscard]] constexpr bool IsKeywordKw(std::u32string_view w) noexcept
		{
			return w == U"def" || w == U"class" || w == U"lambda"
				|| w == U"in" || w == U"is" || w == U"not" || w == U"and" || w == U"or";
		}

		[[nodiscard]] constexpr bool IsTypeKw(std::u32string_view w) noexcept
		{
			return w == U"int" || w == U"float" || w == U"complex" || w == U"bool"
				|| w == U"str" || w == U"bytes" || w == U"bytearray" || w == U"memoryview"
				|| w == U"list" || w == U"dict" || w == U"set" || w == U"frozenset"
				|| w == U"tuple" || w == U"range" || w == U"object" || w == U"type" || w == U"super"
				|| w == U"Exception" || w == U"ValueError" || w == U"TypeError"
				|| w == U"KeyError" || w == U"IndexError" || w == U"RuntimeError"
				|| w == U"AttributeError" || w == U"OSError" || w == U"StopIteration";
		}

		[[nodiscard]] constexpr bool IsConstantKw(std::u32string_view w) noexcept
		{
			return w == U"True" || w == U"False" || w == U"None" || w == U"NotImplemented";
		}

		[[nodiscard]] constexpr bool IsHardKeyword(std::u32string_view w) noexcept
		{
			return IsControlKw(w) || IsKeywordKw(w) || IsConstantKw(w);
		}

		[[nodiscard]] constexpr bool IsDigit(char32_t c) noexcept
		{
			return c >= U'0' && c <= U'9';
		}

		[[nodiscard]] constexpr bool IsIdentifierStart(char32_t c) noexcept
		{
			return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_' || c >= 0x80;
		}

		[[nodiscard]] constexpr bool IsIdentifierChar(char32_t c) noexcept
		{
			return IsIdentifierStart(c) || IsDigit(c);
		}

		[[nodiscard]] constexpr bool IsOpChar(char32_t c) noexcept
		{
			constexpr std::u32string_view ops = U"+-*/%=<>!&|^~?:;,.()[]{}@";
			for (char32_t o : ops)
			{
				if (o == c)
					return true;
			}

			return false;
		}

		[[nodiscard]] constexpr bool IsStringPrefix(std::u32string_view w) noexcept
		{
			if (w.empty() || w.size() > 2)
				return false;

			for (char32_t c : w)
			{
				if (c != U'r' && c != U'R' && c != U'b' && c != U'B'
					&& c != U'f' && c != U'F' && c != U'u' && c != U'U')
					return false;
			}

			return true;
		}

		[[nodiscard]] std::u32string_view SkipSpaces(std::u32string_view s) noexcept
		{
			std::size_t p = 0;

			while (p < s.size() && (s[p] == U' ' || s[p] == U'\t'))
				++p;

			return s.substr(p);
		}

		[[nodiscard]] std::u32string_view TrimRight(std::u32string_view s) noexcept
		{
			std::size_t p = s.size();

			while (p > 0 && (s[p - 1] == U' ' || s[p - 1] == U'\t' || s[p - 1] == U'\r'))
				--p;

			return s.substr(0, p);
		}

		[[nodiscard]] std::u32string_view ReadWord(std::u32string_view s) noexcept
		{
			std::size_t p = 0;

			while (p < s.size() && IsIdentifierChar(s[p]))
				++p;

			return s.substr(0, p);
		}

		[[nodiscard]] bool StartsWithWord(std::u32string_view s, std::u32string_view w) noexcept
		{
			if (s.size() < w.size())
				return false;

			if (s.substr(0, w.size()) != w)
				return false;

			return s.size() == w.size() || !IsIdentifierChar(s[w.size()]);
		}

		void ReadBases(std::u32string_view s, std::vector<std::u32string>& out)
		{
			if (s.empty() || s[0] != U'(')
				return;

			const std::size_t close = s.find(U')');
			const std::u32string_view inner = s.substr(1, close == std::u32string_view::npos ? std::u32string_view::npos : close - 1);

			std::size_t p = 0;

			while (p <= inner.size())
			{
				const std::size_t comma = inner.find(U',', p);
				const std::size_t len = comma == std::u32string_view::npos ? std::u32string_view::npos : comma - p;
				const std::u32string_view item = TrimRight(SkipSpaces(inner.substr(p, len)));

				if (!item.empty() && item.find(U'=') == std::u32string_view::npos && item.find(U'*') == std::u32string_view::npos)
					out.emplace_back(item);

				if (comma == std::u32string_view::npos)
					break;

				p = comma + 1;
			}
		}

		[[nodiscard]] std::u32string_view TripleQuoteOf(PyLineState::Mode mode) noexcept
		{
			return mode == PyLineState::Mode::TripleSingle ? std::u32string_view(U"'''") : std::u32string_view(U"\"\"\"");
		}
	}

	std::vector<std::string_view> PythonFrontend::Extensions() const
	{
		static const std::vector<std::string_view> extensions =
		{
			"py", "pyi", "pyw"
		};

		return extensions;
	}

	std::vector<Token> PythonFrontend::Tokenize(std::u32string_view text) const
	{
		std::vector<Token> out;

		const std::size_t n = text.size();

		std::size_t i = 0;
		uint32_t line = 0;
		uint32_t column = 0;
		bool lineStart = true;
		bool hadSpace = false;

		auto take = [&]() -> char32_t
			{
				const char32_t c = text[i++];

				if (c == U'\n')
				{
					++line;
					column = 0;
				}
				else
					++column;

				return c;
			};

		auto push = [&](TokenKind kind, std::size_t start, uint32_t sline, uint32_t scol)
			{
				Token t{};
				t.kind = kind;
				t.offset = static_cast<uint32_t>(start);
				t.length = static_cast<uint32_t>(i - start);
				t.line = sline;
				t.column = scol;
				t.flags = static_cast<uint8_t>((lineStart ? TokAtLineStart : 0)
					| ((!out.empty() && !hadSpace) ? TokAdjacentToPrev : 0));
				out.push_back(t);
				lineStart = false;
				hadSpace = false;
			};

		while (i < n)
		{
			const char32_t c = text[i];

			if (c == U'\n')
			{
				take();
				lineStart = true;
				hadSpace = false;
				continue;
			}

			if (c == U' ' || c == U'\t' || c == U'\r' || c == U'\f' || c == U'\v')
			{
				take();
				hadSpace = true;
				continue;
			}

			if (c == U'#')
			{
				const std::size_t start = i;
				const uint32_t sl = line;
				const uint32_t sc = column;

				while (i < n && text[i] != U'\n')
					take();

				push(TokenKind::Comment, start, sl, sc);
				continue;
			}

			if (IsIdentifierStart(c))
			{
				const std::size_t start = i;
				const uint32_t sl = line;
				const uint32_t sc = column;

				while (i < n && IsIdentifierChar(text[i]))
					take();

				const std::u32string_view word = text.substr(start, i - start);

				if (i < n && (text[i] == U'"' || text[i] == U'\'') && IsStringPrefix(word))
				{
					const char32_t quote = text[i];
					const bool triple = i + 2 < n && text[i + 1] == quote && text[i + 2] == quote;

					if (triple)
					{
						take();
						take();
						take();

						while (i < n)
						{
							if (text[i] == U'\\' && i + 1 < n)
							{
								take();
								take();
								continue;
							}

							if (text[i] == quote && i + 2 < n && text[i + 1] == quote && text[i + 2] == quote)
							{
								take();
								take();
								take();
								break;
							}

							take();
						}
					}
					else
					{
						take();

						while (i < n)
						{
							if (text[i] == U'\\' && i + 1 < n)
							{
								take();
								take();
								continue;
							}

							if (text[i] == quote)
							{
								take();
								break;
							}

							if (text[i] == U'\n')
								break;

							take();
						}
					}

					push(TokenKind::String, start, sl, sc);
					continue;
				}

				push(IsHardKeyword(word) ? TokenKind::Keyword : TokenKind::Identifier, start, sl, sc);
				continue;
			}

			if (c == U'"' || c == U'\'')
			{
				const std::size_t start = i;
				const uint32_t sl = line;
				const uint32_t sc = column;
				const bool triple = i + 2 < n && text[i + 1] == c && text[i + 2] == c;

				if (triple)
				{
					take();
					take();
					take();

					while (i < n)
					{
						if (text[i] == U'\\' && i + 1 < n)
						{
							take();
							take();
							continue;
						}

						if (text[i] == c && i + 2 < n && text[i + 1] == c && text[i + 2] == c)
						{
							take();
							take();
							take();
							break;
						}

						take();
					}
				}
				else
				{
					take();

					while (i < n)
					{
						if (text[i] == U'\\' && i + 1 < n)
						{
							take();
							take();
							continue;
						}

						if (text[i] == c)
						{
							take();
							break;
						}

						if (text[i] == U'\n')
							break;

						take();
					}
				}

				push(TokenKind::String, start, sl, sc);
				continue;
			}

			if (IsDigit(c) || (c == U'.' && i + 1 < n && IsDigit(text[i + 1])))
			{
				const std::size_t start = i;
				const uint32_t sl = line;
				const uint32_t sc = column;

				while (i < n && (IsIdentifierChar(text[i]) || text[i] == U'.'))
					take();

				push(TokenKind::Number, start, sl, sc);
				continue;
			}

			if (IsOpChar(c))
			{
				const std::size_t start = i;
				const uint32_t sl = line;
				const uint32_t sc = column;

				while (i < n && IsOpChar(text[i]))
					take();

				push(TokenKind::Punct, start, sl, sc);
				continue;
			}

			take();
		}

		return out;
	}

	void PythonFrontend::IndexFile(const IndexRequest& request, std::vector<Definition>& out)
	{
		const std::u32string_view text = request.text;
		const bool withBodies = request.indexBodies;

		struct Level
		{
			int				indent = -1;
			std::u32string	usr;
			std::u32string	qual;
			bool			isClass = false;
			bool			isFunction = false;
			bool			skipBody = false;
			std::vector<std::u32string> globals;
			std::vector<std::u32string> nonlocals;
		};

		struct Target
		{
			std::u32string_view	name;
			std::size_t				col = 0;
		};

		std::vector<Level> stack;
		stack.push_back(Level{ -1, UsrRoot(LangId::Python), {}, false, false, false });

		std::u32string moduleQual;

		if (!request.moduleName.empty())
		{
			std::u32string usr = UsrRoot(LangId::Python);
			std::u32string moduleUsr = usr;
			std::string segment;

			for (std::size_t i = 0; i <= request.moduleName.size(); ++i)
			{
				if (i == request.moduleName.size() || request.moduleName[i] == '.')
				{
					if (!segment.empty())
					{
						std::u32string part;

						for (char c : segment)
							part.push_back(static_cast<char32_t>(static_cast<unsigned char>(c)));

						moduleUsr = usr;
						usr = UsrAppend(usr, UsrSigil::Namespace, part);
						moduleQual = moduleQual.empty() ? part : moduleQual + U"." + part;
						segment.clear();

						Definition m;
						m.usr = usr;
						m.parentUsr = moduleUsr;
						m.qualifiedName = moduleQual;
						m.typeText = moduleQual;
						m.kind = SymbolKind::Module;
						m.isScope = true;
						out.push_back(std::move(m));
					}
				}
				else
					segment.push_back(request.moduleName[i]);
			}

			if (!moduleQual.empty())
				stack.push_back(Level{ -1, std::move(usr), moduleQual, false, false, false });
		}

		std::unordered_set<std::u32string> emitted;

		std::size_t offset = 0;
		uint32_t lineNo = 0;

		std::u32string logical;
		std::vector<uint32_t> logicalLine;
		std::vector<uint32_t> logicalCol;
		std::vector<uint32_t> logicalOffset;

		auto emit = [&](std::u32string_view name, std::size_t col, SymbolKind kind,
			const std::u32string& parentUsr, const std::u32string& parentQual, std::u32string_view typeText,
			char32_t sigil = UsrSigil::Variable)
			{
				Definition d;
				d.usr = UsrAppend(parentUsr, sigil, name);

				if (!emitted.insert(d.usr).second)
					return;

				d.parentUsr = parentUsr;
				d.qualifiedName = parentQual.empty()
					? std::u32string(name)
					: parentQual + U"." + std::u32string(name);
				d.typeText = std::u32string(typeText);
				if (col < logicalLine.size())
				{
					d.offset = logicalOffset[col] + logicalCol[col];
					d.line = logicalLine[col];
					d.column = logicalCol[col];
				}
				else
				{
					d.offset = static_cast<uint32_t>(offset + col);
					d.line = lineNo;
					d.column = static_cast<uint32_t>(col);
				}
				d.kind = kind;
				d.hasBody = true;
				out.push_back(std::move(d));
			};

		auto readTargets = [](std::u32string_view s, std::size_t baseCol, std::vector<Target>& out) -> std::u32string_view
			{
				std::u32string_view rest = SkipSpaces(s);

				for (;;)
				{
					std::size_t lead = 0;

					while (lead < rest.size() && (rest[lead] == U'*' || rest[lead] == U'(' || rest[lead] == U'['))
						++lead;

					const std::u32string_view w = ReadWord(rest.substr(lead));

					if (w.empty() || IsHardKeyword(w))
						return SkipSpaces(rest);

					out.push_back(Target{ w, baseCol + (s.size() - rest.size()) + lead });

					rest = SkipSpaces(rest.substr(lead + w.size()));

					while (!rest.empty() && (rest[0] == U')' || rest[0] == U']'))
						rest = SkipSpaces(rest.substr(1));

					if (rest.empty() || rest[0] != U',')
						return SkipSpaces(rest);

					rest = SkipSpaces(rest.substr(1));
				}
			};

		auto readAsNames = [](std::u32string_view s, std::size_t baseCol, std::vector<Target>& out)
			{
				std::size_t p = 0;

				while (p + 1 < s.size())
				{
					if (s[p] != U'a' || s[p + 1] != U's'
						|| (p > 0 && IsIdentifierChar(s[p - 1]))
						|| (p + 2 < s.size() && IsIdentifierChar(s[p + 2])))
					{
						++p;
						continue;
					}

					std::size_t q = p + 2;

					while (q < s.size() && (s[q] == U' ' || s[q] == U'\t'))
						++q;

					const std::u32string_view w = ReadWord(s.substr(q));

					if (!w.empty())
						out.push_back(Target{ w, baseCol + q });

					p = q + w.size();
				}
			};

		auto classOwner = [&stack]() -> const Level*
			{
				for (auto it = stack.rbegin(); it != stack.rend(); ++it)
				{
					if (it->isClass)
						return &*it;
				}

				return nullptr;
			};

			auto bindsLocal = [&stack](std::u32string_view name) -> bool
			{
				if (stack.empty() || !stack.back().isFunction)
					return true;

				for (const auto& g : stack.back().globals)
					if (g == name)
						return false;

				for (const auto& n : stack.back().nonlocals)
					if (n == name)
						return false;

				return true;
			};

		auto skipAt = [](std::u32string_view s, std::size_t pos)
			{
				while (pos < s.size() && (s[pos] == U' ' || s[pos] == U'\t'))
					++pos;

				return pos;
			};

		auto readDottedAt = [](std::u32string_view s, std::size_t pos, std::u32string& out)
			{
				out.clear();

				for (;;)
				{
					const std::u32string_view w = ReadWord(s.substr(pos));

					if (w.empty())
						return pos;

					if (!out.empty())
						out.push_back(U'.');

					out.append(w);
					pos += w.size();

					if (pos < s.size() && s[pos] == U'.')
					{
						++pos;
						continue;
					}

					return pos;
				}
			};

		std::unordered_map<std::u32string, std::u32string> aliasToQual;

		{
			std::size_t p = 0;

			while (p < text.size())
			{
				const std::size_t nl = text.find(U'\n', p);
				const std::size_t lineEnd = nl == std::u32string_view::npos ? text.size() : nl;

				std::u32string_view core = text.substr(p, lineEnd - p);

				std::size_t k = 0;

				while (k < core.size() && (core[k] == U' ' || core[k] == U'\t'))
					++k;

				core = core.substr(k);

				if (StartsWithWord(core, U"async"))
					core = SkipSpaces(core.substr(5));

				if (StartsWithWord(core, U"import"))
				{
					std::size_t pos = 6;

					for (;;)
					{
						pos = skipAt(core, pos);

						std::u32string module;
						const std::size_t afterModule = readDottedAt(core, pos, module);

						if (module.empty())
							break;
						if (request.includesOut)
							AddModuleFiles(request.includeDirs, module, *request.includesOut);

						const std::size_t dot = module.find(U'.');
						const std::u32string top = dot == std::u32string::npos ? module : module.substr(0, dot);

						aliasToQual[top] = top;

						pos = skipAt(core, afterModule);

						if (StartsWithWord(core.substr(pos), U"as"))
						{
							pos = skipAt(core, pos + 2);

							const std::u32string_view alias = ReadWord(core.substr(pos));

							if (!alias.empty())
							{
								aliasToQual[std::u32string(alias)] = module;
								pos += alias.size();
							}
						}

						pos = skipAt(core, pos);

						if (pos < core.size() && core[pos] == U',')
						{
							++pos;
							continue;
						}

						break;
					}
				}
				else if (StartsWithWord(core, U"from"))
				{
					std::size_t pos = skipAt(core, 4);
					int level = 0;

					while (pos < core.size() && core[pos] == U'.')
					{
						++level;
						++pos;
					}

					std::u32string module;
					const std::size_t afterModule = readDottedAt(core, pos, module);

					std::u32string base;

					if (level > 0)
					{
						base = moduleQual;

						for (int i = 0; i < level && !base.empty(); ++i)
						{
							const std::size_t d = base.rfind(U'.');

							if (d == std::u32string::npos)
								base.clear();
							else
								base.resize(d);
						}
					}

					if (!module.empty())
						base = base.empty() ? module : base + U"." + module;

					if (request.includesOut && !base.empty())
						AddModuleFiles(request.includeDirs, base, *request.includesOut);

					pos = skipAt(core, afterModule);

					if (StartsWithWord(core.substr(pos), U"import") && !base.empty())
					{
						pos = skipAt(core, pos + 6);

						if (pos < core.size() && core[pos] == U'(')
							pos = skipAt(core, pos + 1);

						for (;;)
						{
							pos = skipAt(core, pos);

							if (pos >= core.size())
								break;

							if (core[pos] == U'*')
							{
								if (request.importsOut && !base.empty())
								{
									ImportSpec spec;

									spec.module = AsciiOf(base);
									spec.star = true;

									request.importsOut->push_back(std::move(spec));
								}

								break;
							}

							const std::u32string_view w = ReadWord(core.substr(pos));

							if (w.empty())
								break;

							std::u32string bound(w);

							pos += w.size();
							if (request.includesOut)
								AddModuleFiles(request.includeDirs, base + U"." + std::u32string(w), *request.includesOut);

							const std::size_t afterName = skipAt(core, pos);

							if (StartsWithWord(core.substr(afterName), U"as"))
							{
								const std::size_t aliasPos = skipAt(core, afterName + 2);
								const std::u32string_view alias = ReadWord(core.substr(aliasPos));

								if (!alias.empty())
								{
									bound.assign(alias);
									pos = aliasPos + alias.size();
								}
							}

							aliasToQual[bound] = base + U"." + std::u32string(w);

							pos = skipAt(core, pos);

							if (pos < core.size() && core[pos] == U',')
							{
								++pos;
								continue;
							}

							break;
						}
					}
				}

				if (nl == std::u32string_view::npos)
					break;

				p = nl + 1;
			}
		}

		std::unordered_set<std::u32string> moduleNames;

		if (!moduleQual.empty())
		{
			std::size_t p = 0;

			while (p < text.size())
			{
				const std::size_t nl = text.find(U'\n', p);
				const std::size_t lineEnd = nl == std::u32string_view::npos ? text.size() : nl;

				std::u32string_view core = text.substr(p, lineEnd - p);

				if (!core.empty() && core[0] != U' ' && core[0] != U'\t')
				{
					if (StartsWithWord(core, U"async"))
						core = SkipSpaces(core.substr(5));

					std::u32string_view body;

					if (StartsWithWord(core, U"class"))
						body = SkipSpaces(core.substr(5));
					else if (StartsWithWord(core, U"def"))
						body = SkipSpaces(core.substr(3));

					if (!body.empty())
					{
						const std::u32string_view name = ReadWord(body);

						if (!name.empty())
							moduleNames.insert(std::u32string(name));
					}
				}

				if (nl == std::u32string_view::npos)
					break;

				p = nl + 1;
			}
		}

		auto qualifyType = [&aliasToQual, &moduleNames, &moduleQual](std::u32string_view type) -> std::u32string
			{
				std::u32string qualified;
				std::size_t i = 0;

				while (i < type.size())
				{
					if (!IsIdentifierStart(type[i]))
					{
						qualified.push_back(type[i]);
						++i;
						continue;
					}

					std::size_t end = i;

					while (end < type.size() && (IsIdentifierChar(type[end]) || type[end] == U'.'))
						++end;

					const std::u32string_view head = type.substr(i, end - i);
					const std::size_t dot = head.find(U'.');
					const std::u32string first(dot == std::u32string_view::npos ? head : head.substr(0, dot));

					const auto it = aliasToQual.find(first);

					if (it != aliasToQual.end())
					{
						qualified.append(it->second);

						if (dot != std::u32string_view::npos)
							qualified.append(head.substr(dot));
					}
					else if (dot == std::u32string_view::npos && !moduleQual.empty() && moduleNames.count(first) != 0)
					{
						qualified.append(moduleQual);
						qualified.push_back(U'.');
						qualified.append(head);
					}
					else
						qualified.append(head);

					i = end;
				}

				return qualified;
			};

		auto splitTypeArgs = [](std::u32string_view s, char32_t sep, std::vector<std::u32string_view>& out)
			{
				int depth = 0;
				std::size_t start = 0;

				for (std::size_t i = 0; i < s.size(); ++i)
				{
					const char32_t c = s[i];

					if (c == U'(' || c == U'[' || c == U'{')
						++depth;
					else if (c == U')' || c == U']' || c == U'}')
						--depth;
					else if (c == sep && depth == 0)
					{
						out.push_back(s.substr(start, i - start));
						start = i + 1;
					}
				}

				out.push_back(s.substr(start));
			};

		auto isNoneType = [](std::u32string_view s)
			{
				return s == U"None" || s == U"NoneType";
			};

		auto unwrapNone = [&splitTypeArgs, &isNoneType](const std::u32string& type) -> std::u32string
			{
				if (type.find(U'|') != std::u32string::npos)
				{
					std::vector<std::u32string_view> parts;
					splitTypeArgs(type, U'|', parts);

					std::u32string kept;
					bool multi = false;

					for (auto part : parts)
					{
						while (!part.empty() && (part.front() == U' ' || part.front() == U'\t'))
							part.remove_prefix(1);

						while (!part.empty() && (part.back() == U' ' || part.back() == U'\t'))
							part.remove_suffix(1);

						if (part.empty() || isNoneType(part))
							continue;

						if (!kept.empty())
							multi = true;

						kept.assign(part);
					}

					if (!multi && !kept.empty())
						return kept;

					return type;
				}

				const std::size_t open = type.find(U'[');

				if (open == std::u32string::npos || type.back() != U']')
					return type;

				const std::u32string_view head(type.data(), open);

				if (head != U"typing.Optional" && head != U"Optional" && head != U"typing.Union" && head != U"Union")
					return type;

				std::vector<std::u32string_view> args;
				splitTypeArgs(std::u32string_view(type).substr(open + 1, type.size() - open - 2), U',', args);

				std::u32string kept;
				bool multi = false;

				for (auto part : args)
				{
					while (!part.empty() && (part.front() == U' ' || part.front() == U'\t'))
						part.remove_prefix(1);

					while (!part.empty() && (part.back() == U' ' || part.back() == U'\t'))
						part.remove_suffix(1);

					if (part.empty() || isNoneType(part))
						continue;

					if (!kept.empty())
						multi = true;

					kept.assign(part);
				}

				if (!multi && !kept.empty())
					return kept;

				return type;
			};

		auto expandType = [&qualifyType, &unwrapNone](std::u32string_view type) -> std::u32string
			{
				while (!type.empty() && (type.front() == U' ' || type.front() == U'\t'))
					type.remove_prefix(1);

				while (!type.empty() && (type.back() == U' ' || type.back() == U'\t'))
					type.remove_suffix(1);

				if (type.empty())
					return {};

				return unwrapNone(qualifyType(type));
			};

		auto skipQuoted = [](std::u32string_view s, std::size_t pos) -> std::size_t
			{
				const char32_t quote = s[pos];
				std::size_t i = pos + 1;

				while (i < s.size())
				{
					if (s[i] == U'\\')
					{
						i += 2;
						continue;
					}

					if (s[i] == quote)
						return i + 1;

					++i;
				}

				return s.size();
			};

				auto hasTopLevelColon = [&](std::u32string_view s) -> bool
					{
						int depth = 0;

						for (std::size_t i = 0; i < s.size(); ++i)
						{
							const char32_t c = s[i];

							if (c == U'\'' || c == U'"')
							{
								i = skipQuoted(s, i) - 1;
								continue;
							}

							if (c == U'(' || c == U'[' || c == U'{')
								++depth;
							else if (c == U')' || c == U']' || c == U'}')
								--depth;
							else if (c == U':' && depth == 0)
								return true;
						}

						return false;
					};
		auto findTopComma = [&](std::u32string_view s, std::size_t from) -> std::size_t
		{
			int depth = 0;

			for (std::size_t i = from; i < s.size(); ++i)
			{
				const char32_t c = s[i];

				if (c == U'\'' || c == U'"')
				{
					i = skipQuoted(s, i) - 1;
					continue;
				}

				if (c == U'(' || c == U'[' || c == U'{')
				{
					++depth;
					continue;
				}

				if (c == U')' || c == U']' || c == U'}')
				{
					if (depth > 0)
						--depth;

					continue;
				}

				if (c == U',' && depth == 0)
					return i;
			}

			return std::u32string_view::npos;
		};

		auto findMatchingParen = [&](std::u32string_view s, std::size_t open) -> std::size_t
		{
			int depth = 0;

			for (std::size_t i = open; i < s.size(); ++i)
			{
				const char32_t c = s[i];

				if (c == U'\'' || c == U'"')
				{
					i = skipQuoted(s, i) - 1;
					continue;
				}

				if (c == U'(')
					++depth;
				else if (c == U')')
				{
					--depth;

					if (depth == 0)
						return i;
				}
			}

			return std::u32string_view::npos;
		};

		auto emitLocal = [&](std::u32string_view name, std::size_t col, std::u32string_view typeText)
			{
				if (name.empty() || name == U"_" || IsHardKeyword(name) || !bindsLocal(name))
					return;

				const SymbolKind kind = stack.back().isClass ? SymbolKind::Field : SymbolKind::Variable;
				emit(name, col, kind, stack.back().usr, stack.back().qual, typeText);
			};

		auto readLambdaParams = [&](std::u32string_view s, std::size_t baseCol, std::size_t pos)
			{
				for (;;)
				{
					const std::size_t comma = s.find(U',', pos);
					std::u32string_view item = s.substr(pos, comma == std::u32string_view::npos ? std::u32string_view::npos : comma - pos);

					const std::size_t colon = item.find(U':');
					bool stop = false;

					if (colon != std::u32string_view::npos)
					{
						item = item.substr(0, colon);
						stop = true;
					}

					std::size_t lead = 0;

					while (lead < item.size() && (item[lead] == U' ' || item[lead] == U'\t' || item[lead] == U'*'))
						++lead;

					const std::u32string_view w = ReadWord(item.substr(lead));

					if (!w.empty())
						emitLocal(w, baseCol + pos + lead, {});

					if (stop || comma == std::u32string_view::npos)
						break;

					pos = comma + 1;
				}
			};

		auto scanCaseTargets = [&](std::u32string_view body, std::size_t baseCol)
			{
				std::size_t end = body.size();
				int depth = 0;

				for (std::size_t i = 0; i < body.size(); ++i)
				{
					const char32_t c = body[i];

					if (c == U'\'' || c == U'"')
					{
						i = skipQuoted(body, i) - 1;
						continue;
					}

					if (c == U'(' || c == U'[' || c == U'{')
					{
						++depth;
						continue;
					}

					if (c == U')' || c == U']' || c == U'}')
					{
						--depth;
						continue;
					}

					if (depth != 0)
						continue;

					if (c == U':')
					{
						end = i;
						break;
					}

					if (c == U'i' && i > 0 && (body[i - 1] == U' ' || body[i - 1] == U'\t') && StartsWithWord(body.substr(i), U"if"))
					{
						end = i;
						break;
					}
				}

				const std::u32string_view pattern = body.substr(0, end);

				std::size_t p = 0;

				while (p < pattern.size())
				{
					const char32_t c = pattern[p];

					if (c == U'\'' || c == U'"')
					{
						p = skipQuoted(pattern, p);
						continue;
					}

					if (!IsIdentifierStart(c))
					{
						++p;
						continue;
					}

					const std::size_t start = p;
					const std::u32string_view w = ReadWord(pattern.substr(p));
					bool dotted = false;

					p += w.size();

					while (p < pattern.size() && pattern[p] == U'.')
					{
						const std::u32string_view tail = ReadWord(pattern.substr(p + 1));

						if (tail.empty())
							break;

						p += 1 + tail.size();
						dotted = true;
					}

					const std::size_t after = skipAt(pattern, p);
					const char32_t next = after < pattern.size() ? pattern[after] : char32_t{};

					if (dotted || IsConstantKw(w) || w == U"_")
						continue;

					if (w == U"as" || w == U"if" || w == U"and" || w == U"or" || w == U"not" || w == U"in" || w == U"is")
						continue;

					if (next == U'(' || next == U'=' || next == U':')
						continue;

					emitLocal(w, baseCol + start, {});
				}
			};

		auto scanInlineBindings = [&](std::u32string_view core, std::size_t coreCol)
			{
				int depth = 0;
				std::size_t i = 0;

				while (i < core.size())
				{
					const char32_t c = core[i];

					if (c == U'\'' || c == U'"')
					{
						i = skipQuoted(core, i);
						continue;
					}

					if (c == U'#')
						break;

					if (c == U'(' || c == U'[' || c == U'{')
					{
						++depth;
						++i;
						continue;
					}

					if (c == U')' || c == U']' || c == U'}')
					{
						if (depth > 0)
							--depth;

						++i;
						continue;
					}

					if (c == U':' && i + 1 < core.size() && core[i + 1] == U'=')
					{
						std::size_t e = i;

						while (e > 0 && (core[e - 1] == U' ' || core[e - 1] == U'\t'))
							--e;

						std::size_t b = e;

						while (b > 0 && IsIdentifierChar(core[b - 1]))
							--b;

						if (b < e)
							emitLocal(core.substr(b, e - b), coreCol + b, {});

						i += 2;
						continue;
					}

					if (IsIdentifierStart(c) && (i == 0 || !IsIdentifierChar(core[i - 1])))
					{
						const std::u32string_view w = ReadWord(core.substr(i));

						if (w == U"for" && depth > 0)
						{
							std::vector<Target> targets;
							const std::u32string_view after = readTargets(core.substr(i + 3), coreCol + i + 3, targets);

							if (!targets.empty() && StartsWithWord(after, U"in"))
							{
								for (const auto& t : targets)
									emitLocal(t.name, t.col, {});
							}
						}
						else if (w == U"lambda")
							readLambdaParams(core, coreCol, i + 6);

						i += w.size();
						continue;
					}

					++i;
				}
			};

		auto bracketDepthOf = [&](std::u32string_view s) -> int
		{
			int depth = 0;

			for (std::size_t i = 0; i < s.size(); ++i)
			{
				const char32_t c = s[i];

				if (c == U'\'' || c == U'"')
				{
					i = skipQuoted(s, i) - 1;
					continue;
				}

				if (c == U'(' || c == U'[' || c == U'{')
					++depth;
				else if (c == U')' || c == U']' || c == U'}')
					--depth;
			}

			return depth;
		};

		auto cutComment = [&](std::u32string_view s) -> std::u32string_view
		{
			for (std::size_t i = 0; i < s.size(); ++i)
			{
				const char32_t c = s[i];

				if (c == U'\'' || c == U'"')
				{
					i = skipQuoted(s, i) - 1;
					continue;
				}

				if (c == U'#')
					return s.substr(0, i);
			}

			return s;
		};

		while (offset < text.size())
		{
			std::size_t nl = text.find(U'\n', offset);
			std::size_t lineEnd = nl == std::u32string_view::npos ? text.size() : nl;
			std::u32string_view line = text.substr(offset, lineEnd - offset);

			std::size_t k = 0;
			int indent = 0;

			while (k < line.size())
			{
				if (line[k] == U' ')
				{
					++indent;
					++k;
				}
				else if (line[k] == U'\t')
				{
					indent += 4;
					++k;
				}
				else
					break;
			}

			const bool blank = k >= line.size() || line[k] == U'#';

			if (blank)
			{
				if (nl == std::u32string_view::npos)
					break;

				offset = nl + 1;
				++lineNo;
				continue;
			}

			logical.clear();
			logicalLine.clear();
			logicalCol.clear();
			logicalOffset.clear();

			std::size_t segOffset = offset;
			uint32_t segLine = lineNo;

			auto appendSegment = [&](std::u32string_view seg, std::size_t startCol)
			{
				for (std::size_t q = 0; q < seg.size(); ++q)
				{
					logical.push_back(seg[q]);
					logicalLine.push_back(segLine);
					logicalCol.push_back(static_cast<uint32_t>(startCol + q));
					logicalOffset.push_back(static_cast<uint32_t>(segOffset));
				}
			};

			appendSegment(cutComment(line.substr(k)), k);

			for (;;)
			{
				bool joins = (bracketDepthOf(logical) > 0);

				if (!joins && !logical.empty() && logical.back() == U'\\')
				{
					logical.pop_back();
					logicalLine.pop_back();
					logicalCol.pop_back();
					logicalOffset.pop_back();
					joins = true;
				}

				if (!joins || nl == std::u32string_view::npos)
					break;

				offset = nl + 1;
				++lineNo;

				nl = text.find(U'\n', offset);
				lineEnd = nl == std::u32string_view::npos ? text.size() : nl;
				line = text.substr(offset, lineEnd - offset);

				if (!logical.empty())
				{
					logical.push_back(U' ');
					logicalLine.push_back(segLine);
					logicalCol.push_back(0);
					logicalOffset.push_back(0);
				}

				segOffset = offset;
				segLine = lineNo;

				std::size_t sk = 0;

				while (sk < line.size() && (line[sk] == U' ' || line[sk] == U'\t'))
					++sk;

				appendSegment(cutComment(line.substr(sk)), sk);
			}

			{
				while (stack.size() > 1 && indent <= stack.back().indent)
					stack.pop_back();

				if (!stack.back().skipBody)
				{
					std::u32string_view core = logical;
					std::size_t coreCol = 0;

					if (StartsWithWord(core, U"async"))
					{
						core = SkipSpaces(core.substr(5));
						coreCol = logical.size() - core.size();
					}

					scanInlineBindings(core, coreCol);

					if (StartsWithWord(core, U"class"))
					{
						const std::u32string_view body = SkipSpaces(core.substr(5));
						const std::u32string_view name = ReadWord(body);

						if (!name.empty())
						{
							const std::size_t bodyCol = coreCol + 5 + (core.size() - 5 - body.size());

							std::vector<std::u32string> bases;
							ReadBases(body.substr(name.size()), bases);

							Definition d;
							d.usr = UsrAppend(stack.back().usr, UsrSigil::Type, name);
							d.parentUsr = stack.back().usr;
							d.qualifiedName = stack.back().qual.empty()
								? std::u32string(name)
								: stack.back().qual + U"." + std::u32string(name);
							d.signature = TrimRight(std::u32string_view(logical));
							d.bases = std::move(bases);
							if (bodyCol < logicalLine.size())
							{
								d.offset = logicalOffset[bodyCol] + logicalCol[bodyCol];
								d.line = logicalLine[bodyCol];
								d.column = logicalCol[bodyCol];
							}
							else
							{
								d.offset = static_cast<uint32_t>(offset + bodyCol);
								d.line = lineNo;
								d.column = static_cast<uint32_t>(bodyCol);
							}
							d.kind = SymbolKind::Type;
							d.isScope = true;
							d.hasBody = true;
							out.push_back(d);

							Level level;
							level.indent = indent;
							level.usr = d.usr;
							level.qual = d.qualifiedName;
							level.isClass = true;
							stack.push_back(std::move(level));
						}
					}
					else if (StartsWithWord(core, U"def"))
					{
						const std::u32string_view body = SkipSpaces(core.substr(3));
						const std::u32string_view name = ReadWord(body);

						if (!name.empty())
						{
							const std::size_t bodyCol = coreCol + 3 + (core.size() - 3 - body.size());

							std::u32string signature(TrimRight(std::u32string_view(logical)));

							while (!signature.empty() && (signature.back() == U':' || signature.back() == U' ' || signature.back() == U'\t'))
								signature.pop_back();

							std::u32string typeText;
							const std::size_t arrow = signature.find(U"->");

							if (arrow != std::u32string::npos)
								typeText = expandType(TrimRight(SkipSpaces(std::u32string_view(signature).substr(arrow + 2))));

							Definition d;
							d.usr = UsrAppend(stack.back().usr, UsrSigil::Function, name);
							d.parentUsr = stack.back().usr;
							d.qualifiedName = stack.back().qual.empty()
								? std::u32string(name)
								: stack.back().qual + U"." + std::u32string(name);
							d.signature = std::move(signature);
							d.typeText = std::move(typeText);
							if (bodyCol < logicalLine.size())
							{
								d.offset = logicalOffset[bodyCol] + logicalCol[bodyCol];
								d.line = logicalLine[bodyCol];
								d.column = logicalCol[bodyCol];
							}
							else
							{
								d.offset = static_cast<uint32_t>(offset + bodyCol);
								d.line = lineNo;
								d.column = static_cast<uint32_t>(bodyCol);
							}
							d.kind = stack.back().isClass ? SymbolKind::Method : SymbolKind::Function;
							d.hasBody = true;
							out.push_back(d);

							const std::size_t open = body.find(U'(');

							if (withBodies && open != std::u32string_view::npos)
							{
								const std::size_t close = findMatchingParen(body, open);

								if (close != std::u32string_view::npos && close > open + 1)
								{
									const std::u32string_view inner = body.substr(open + 1, close - open - 1);
									const std::size_t innerCol = bodyCol + open + 1;

									std::size_t p = 0;

									while (p <= inner.size())
									{
										const std::size_t comma = findTopComma(inner, p);
										const std::size_t len = comma == std::u32string_view::npos ? std::u32string_view::npos : comma - p;
										const std::u32string_view item = inner.substr(p, len);

										std::size_t lead = 0;

										while (lead < item.size() && (item[lead] == U' ' || item[lead] == U'\t' || item[lead] == U'*'))
											++lead;

										const std::u32string_view param = ReadWord(item.substr(lead));

										if (param == U"self" || param == U"cls")
										{
											if (const Level* owner = classOwner())
												emit(param, innerCol + p + lead, SymbolKind::Variable, d.usr, d.qualifiedName, owner->qual);
										}
										else if (!param.empty() && !IsHardKeyword(param))
										{
											const std::u32string_view tail = SkipSpaces(item.substr(lead + param.size()));

											std::u32string_view paramType;

											if (!tail.empty() && tail[0] == U':')
											{
												const std::size_t eq = tail.find(U'=');
												paramType = TrimRight(SkipSpaces(tail.substr(1, eq == std::u32string_view::npos ? std::u32string_view::npos : eq - 1)));
											}

											emit(param, innerCol + p + lead, SymbolKind::Variable, d.usr, d.qualifiedName, expandType(paramType));
										}

										if (comma == std::u32string_view::npos)
											break;

										p = comma + 1;
									}
								}
							}

							Level level;
							level.indent = indent;
							level.usr = d.usr;
							level.qual = d.qualifiedName;
							level.isFunction = true;
							level.skipBody = !withBodies;
							stack.push_back(std::move(level));
						}
					}
					else if (StartsWithWord(core, U"global") || StartsWithWord(core, U"nonlocal"))
					{
						const bool isGlobal = StartsWithWord(core, U"global");
						const std::size_t keywordLen = isGlobal ? 6 : 8;

						std::vector<Target> declared;
						readTargets(core.substr(keywordLen), coreCol + keywordLen, declared);

						if (!declared.empty() && !stack.empty())
						{
							auto& sink = isGlobal ? stack.back().globals : stack.back().nonlocals;

							for (const auto& t : declared)
								sink.push_back(std::u32string(t.name));
						}
					}
					else if (StartsWithWord(core, U"for"))
					{
						std::vector<Target> targets;
						const std::u32string_view after = readTargets(core.substr(3), coreCol + 3, targets);

						if (!targets.empty() && StartsWithWord(after, U"in"))
						{
							const SymbolKind kind = stack.back().isClass ? SymbolKind::Field : SymbolKind::Variable;

							for (const auto& t : targets)
								{
									if (bindsLocal(t.name))
										emit(t.name, t.col, kind, stack.back().usr, stack.back().qual, {});
								}
						}
					}
					else if (StartsWithWord(core, U"import") || StartsWithWord(core, U"from"))
					{
						const bool fromForm = StartsWithWord(core, U"from");

						std::size_t pos = fromForm ? 4 : 6;

						if (!fromForm)
						{
							for (;;)
							{
								pos = skipAt(core, pos);

								if (pos >= core.size())
									break;

								std::u32string module;
								const std::size_t afterModule = readDottedAt(core, pos, module);

								if (module.empty())
									break;

								const std::size_t dot = module.find(U'.');

								const std::u32string top = dot == std::u32string::npos ? module : module.substr(0, dot);

								std::u32string bound = top;
								std::u32string boundType = top;
								std::size_t boundCol = coreCol + pos;

								pos = skipAt(core, afterModule);

								if (StartsWithWord(core.substr(pos), U"as"))
								{
									pos = skipAt(core, pos + 2);

									const std::u32string_view alias = ReadWord(core.substr(pos));

									if (!alias.empty())
									{
										bound.assign(alias);
										boundType = module;
										boundCol = coreCol + pos;
										pos += alias.size();
									}
								}

								emit(bound, boundCol, SymbolKind::Alias, stack.back().usr, stack.back().qual, boundType, UsrSigil::Alias);

								pos = skipAt(core, pos);

								if (pos < core.size() && core[pos] == U',')
								{
									++pos;
									continue;
								}

								break;
							}
						}
						else
						{
							pos = skipAt(core, pos);

							int level = 0;

							while (pos < core.size() && core[pos] == U'.')
							{
								++level;
								++pos;
							}

							std::u32string module;
							const std::size_t afterModule = readDottedAt(core, pos, module);

							std::u32string base;

							if (level > 0)
							{
								base = moduleQual;

								for (int i = 0; i < level && !base.empty(); ++i)
								{
									const std::size_t dot = base.rfind(U'.');

									if (dot == std::u32string::npos)
										base.clear();
									else
										base.resize(dot);
								}

								if (base.empty())
									continue;
							}

							if (!module.empty())
								base = base.empty() ? module : base + U"." + module;

							pos = skipAt(core, afterModule);

							if (!StartsWithWord(core.substr(pos), U"import"))
								continue;

							pos = skipAt(core, pos + 6);

							if (pos < core.size() && core[pos] == U'(')
								pos = skipAt(core, pos + 1);

							for (;;)
							{
								pos = skipAt(core, pos);

								if (pos >= core.size())
									break;

								if (core[pos] == U'*')
									break;

								const std::u32string_view w = ReadWord(core.substr(pos));

								if (w.empty())
									break;

								const std::size_t nameCol = coreCol + pos;
								pos += w.size();

								std::u32string bound(w);
								std::size_t boundCol = nameCol;

								const std::size_t afterName = skipAt(core, pos);

								if (StartsWithWord(core.substr(afterName), U"as"))
								{
									pos = skipAt(core, afterName + 2);

									const std::u32string_view alias = ReadWord(core.substr(pos));

									if (!alias.empty())
									{
										bound.assign(alias);
										boundCol = coreCol + pos;
										pos += alias.size();
									}
								}

								std::u32string typeText = base;

								if (!typeText.empty())
									typeText.push_back(U'.');

								typeText.append(w);

								emit(bound, boundCol, SymbolKind::Alias, stack.back().usr, stack.back().qual, typeText, UsrSigil::Alias);

								pos = skipAt(core, pos);

								if (pos < core.size() && core[pos] == U',')
								{
									++pos;
									continue;
								}

								break;
							}
						}
					}
					else if (StartsWithWord(core, U"with") || StartsWithWord(core, U"except"))
					{
						const std::size_t kwLen = StartsWithWord(core, U"with") ? 4 : 6;

						std::vector<Target> names;
						readAsNames(core.substr(kwLen), coreCol + kwLen, names);

						if (!names.empty())
						{
							const SymbolKind kind = stack.back().isClass ? SymbolKind::Field : SymbolKind::Variable;

							for (const auto& t : names)
								{
									if (bindsLocal(t.name))
										emit(t.name, t.col, kind, stack.back().usr, stack.back().qual, {});
								}
						}
					}
					else if (StartsWithWord(core, U"case") && hasTopLevelColon(core.substr(4)))
					{
						scanCaseTargets(core.substr(4), coreCol + 4);
					}
					else if (StartsWithWord(core, U"self") && stack.back().isFunction)
					{
						const std::u32string_view after = SkipSpaces(core.substr(4));

						if (!after.empty() && after[0] == U'.')
						{
							const std::u32string_view field = ReadWord(after.substr(1));

							if (!field.empty())
							{
								const std::u32string_view tail = SkipSpaces(after.substr(1 + field.size()));

								std::u32string_view fieldType;
								bool declares = false;

								if (!tail.empty() && tail[0] == U'=')
									declares = true;
								else if (!tail.empty() && tail[0] == U':')
								{
									const std::size_t eq = tail.find(U'=');
									fieldType = TrimRight(SkipSpaces(tail.substr(1, eq == std::u32string_view::npos ? std::u32string_view::npos : eq - 1)));
									declares = true;
								}

								if (declares)
								{
									if (const Level* owner = classOwner())
										emit(field, coreCol + 4 + (core.size() - 4 - after.size()) + 1, SymbolKind::Field, owner->usr, owner->qual, expandType(fieldType));
								}
							}
						}
					}
					else
					{
						std::vector<Target> targets;
						const std::u32string_view after = readTargets(core, coreCol, targets);

						if (!targets.empty() && !after.empty() && (after[0] == U'=' || after[0] == U':'))
						{
							std::u32string_view typeText;

							if (after[0] == U':')
							{
								const std::size_t eq = after.find(U'=');
								typeText = TrimRight(SkipSpaces(after.substr(1, eq == std::u32string_view::npos ? std::u32string_view::npos : eq - 1)));
							}

							const SymbolKind kind = stack.back().isClass ? SymbolKind::Field : SymbolKind::Variable;

							for (const auto& t : targets)
								{
									if (bindsLocal(t.name))
										emit(t.name, t.col, kind, stack.back().usr, stack.back().qual, expandType(typeText));
								}
						}
					}
				}
			}

			if (nl == std::u32string_view::npos)
				break;

			offset = nl + 1;
			++lineNo;
		}
	}

	void PythonFrontend::HighlightLine(std::u32string_view s, const HighlightState& in, HighlightState& out, std::vector<HighlightSpan>& spans) const
	{
		spans.clear();

		PyLineState st;
		if (!ReadHighlightState(in, kPyStateKind, st))
			st = PyLineState{};

		const int n = static_cast<int>(s.size());
		int i = 0;

		auto push = [&](int a, int b, HighlightRole role)
			{
				if (b > a)
					spans.push_back({ static_cast<uint32_t>(a), static_cast<uint32_t>(b - a), role });
			};

		if (st.mode != PyLineState::Mode::Normal) [[unlikely]]
		{
			const std::u32string_view closer = TripleQuoteOf(st.mode);
			const std::size_t pos = s.find(closer);

			if (pos != std::u32string_view::npos)
			{
				push(0, static_cast<int>(pos + closer.size()), HighlightRole::String);
				i = static_cast<int>(pos + closer.size());
				st.mode = PyLineState::Mode::Normal;
			}
			else
			{
				push(0, n, HighlightRole::String);
				WriteHighlightState(out, kPyStateKind, st);
				return;
			}
		}

		while (i < n)
		{
			const char32_t c = s[(size_t)i];

			if (c == U'#') [[unlikely]]
			{
				push(i, n, HighlightRole::Comment);
				break;
			}

			if (c == U'"' || c == U'\'')
			{
				const bool triple = i + 2 < n && s[(size_t)i + 1] == c && s[(size_t)i + 2] == c;

				if (triple)
				{
					const std::u32string_view closer = TripleQuoteOf(
						c == U'\'' ? PyLineState::Mode::TripleSingle : PyLineState::Mode::TripleDouble);

					const std::size_t pos = s.find(closer, static_cast<size_t>(i) + 3);

					if (pos != std::u32string_view::npos)
					{
						push(i, static_cast<int>(pos + closer.size()), HighlightRole::String);
						i = static_cast<int>(pos + closer.size());
					}
					else
					{
						push(i, n, HighlightRole::String);
						st.mode = c == U'\'' ? PyLineState::Mode::TripleSingle : PyLineState::Mode::TripleDouble;
						WriteHighlightState(out, kPyStateKind, st);
						return;
					}

					continue;
				}

				int p = i + 1;
				while (p < n)
				{
					if (s[(size_t)p] == U'\\' && p + 1 < n)
					{
						p += 2;
						continue;
					}

					if (s[(size_t)p] == c)
					{
						++p;
						break;
					}

					++p;
				}

				push(i, p, HighlightRole::String);
				i = p;
				continue;
			}

			if (IsDigit(c) || (c == U'.' && i + 1 < n && IsDigit(s[(size_t)i + 1])))
			{
				int p = i;
				while (p < n && (IsIdentifierChar(s[(size_t)p]) || s[(size_t)p] == U'.'))
					++p;

				push(i, p, HighlightRole::Number);
				i = p;
				continue;
			}

			if (IsIdentifierStart(c)) [[likely]]
			{
				int p = i;
				while (p < n && IsIdentifierChar(s[(size_t)p]))
					++p;

				const std::u32string_view w = s.substr((size_t)i, (size_t)(p - i));

				HighlightRole role = HighlightRole::Identifier;
				if (IsControlKw(w))				role = HighlightRole::Control;
				else if (IsKeywordKw(w))		role = HighlightRole::Keyword;
				else if (IsTypeKw(w))			role = HighlightRole::Type;
				else if (IsConstantKw(w))		role = HighlightRole::Macro;
				else
				{
					int q = p;
					while (q < n && (s[(size_t)q] == U' ' || s[(size_t)q] == U'\t'))
						++q;

					if (q < n && s[(size_t)q] == U'(')
						role = HighlightRole::Function;
				}

				push(i, p, role);
				i = p;
				continue;
			}

			if (IsOpChar(c))
			{
				int p = i;
				while (p < n && IsOpChar(s[(size_t)p]))
					++p;

				push(i, p, HighlightRole::Operator);
				i = p;
				continue;
			}

			++i;
		}

		WriteHighlightState(out, kPyStateKind, PyLineState{});
	}
}
