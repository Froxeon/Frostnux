#include "fxpch.h"
#include "Preprocessor.h"
#include "Frostnux/Language/Cpp/ConditionEval.h"
#include "Frostnux/Language/Cpp/Directive.h"
#include "Frostnux/Language/Cpp/Lexer.h"

namespace Frostnux::Language::Cpp
{
	namespace
	{
		std::string Narrow(std::u32string_view s)
		{
			std::string o;
			o.reserve(s.size());
			for (char32_t c : s)
				o.push_back(c < 0x80 ? static_cast<char>(c) : '?');
			return o;
		}

		void DefineBuiltin(MacroTable& m, const char32_t* name, const char32_t* value)
		{
			Directive d;
			d.kind = DirectiveKind::Define;
			d.text = U"define ";
			d.text += name;
			d.text += U' ';
			d.text += value;

			const std::vector<Token> toks = Lexer::Tokenize(d.text);
			for (std::size_t i = 1; i < toks.size(); ++i)
			{
				if (toks[i].kind == TokenKind::EndOfFile)
					break;
				d.args.push_back(toks[i]);
			}

			d.macroName.assign(name);
			m.Define(d);
		}
	}

	Preprocessor::Preprocessor(FileTable& files, PPConfig config)
		: m_Files(files), m_Config(std::move(config))
	{
	}

	void Preprocessor::InstallBuiltins()
	{
		DefineBuiltin(m_Macros, U"__cplusplus", U"202002L");
		DefineBuiltin(m_Macros, U"__GNUC__", U"15");
		DefineBuiltin(m_Macros, U"__GNUC_MINOR__", U"2");
		DefineBuiltin(m_Macros, U"__GNUC_PATCHLEVEL__", U"0");
		DefineBuiltin(m_Macros, U"__x86_64__", U"1");
		DefineBuiltin(m_Macros, U"__x86_64", U"1");
		DefineBuiltin(m_Macros, U"_WIN32", U"1");
		DefineBuiltin(m_Macros, U"__WIN32__", U"1");
		DefineBuiltin(m_Macros, U"_WIN64", U"1");
		DefineBuiltin(m_Macros, U"__WIN64__", U"1");
		DefineBuiltin(m_Macros, U"__MINGW32__", U"1");
		DefineBuiltin(m_Macros, U"__MINGW64__", U"1");
		DefineBuiltin(m_Macros, U"__STDC__", U"1");
		DefineBuiltin(m_Macros, U"__STDC_VERSION__", U"201710L");
		DefineBuiltin(m_Macros, U"__SIZEOF_POINTER__", U"8");
		DefineBuiltin(m_Macros, U"__SIZEOF_SHORT__", U"2");
		DefineBuiltin(m_Macros, U"__SIZEOF_INT__", U"4");
		DefineBuiltin(m_Macros, U"__SIZEOF_LONG__", U"4");
		DefineBuiltin(m_Macros, U"__SIZEOF_LONG_LONG__", U"8");
		DefineBuiltin(m_Macros, U"__SIZEOF_FLOAT__", U"4");
		DefineBuiltin(m_Macros, U"__SIZEOF_DOUBLE__", U"8");
	}

	PPResult Preprocessor::Run(FileId root)
	{
		PPResult out;

		if (m_Config.installBuiltins)
			InstallBuiltins();

		ProcessFile(root, 0, out);
		return out;
	}

	void Preprocessor::ScanGuard(const std::vector<Token>& toks, std::u32string_view text, FileState& state) const
	{
		std::size_t first = toks.size();
		std::size_t last = toks.size();

		for (std::size_t i = 0; i < toks.size(); ++i)
		{
			if (toks[i].kind == TokenKind::Comment || toks[i].kind == TokenKind::EndOfFile)
				continue;
			if (first == toks.size())
				first = i;
			last = i;
		}

		if (first == toks.size() || last == first)
			return;
		if (toks[first].kind != TokenKind::Preprocessor || toks[last].kind != TokenKind::Preprocessor)
			return;

		const Directive a = ParseDirective(text, toks[first], FileId{});
		if (a.kind != DirectiveKind::Ifndef || a.macroName.empty())
			return;

		const Directive b = ParseDirective(text, toks[last], FileId{});
		if (b.kind != DirectiveKind::Endif)
			return;

		state.guard = a.macroName;
	}

	bool Preprocessor::EvalDirective(const Directive& d, PPResult& out)
	{
		if (d.kind == DirectiveKind::Ifdef || d.kind == DirectiveKind::Ifndef)
		{
			const bool def = !d.macroName.empty() && m_Macros.Find(d.macroName) != nullptr;
			return (d.kind == DirectiveKind::Ifdef) ? def : !def;
		}

		const EvalResult r = EvaluateCondition(d, m_Macros, out.notes);

		if (!r.ok)
		{
			PPNote n;
			n.file = d.file;
			n.line = d.line;
			n.message = U"#if expression error";
			out.notes.push_back(std::move(n));
		}

		return r.value;
	}

	FileId Preprocessor::ResolveInclude(FileId from, std::u32string_view spec, bool system, bool& isSystemDir)
	{
		isSystemDir = false;

		const std::string rel = Narrow(spec);
		if (rel.empty())
			return FileId{};

		auto try_dir = [&](const std::filesystem::path& dir, bool isSys) -> FileId
		{
			const std::filesystem::path full = dir / rel;

			std::error_code ec;
			if (!std::filesystem::exists(full, ec))
				return FileId{};

			std::u32string text;

			if (m_Config.mode == PPMode::Full && m_Config.followIncludes)
			{
				std::string err;
				if (!LoadFileText(full, text, err))
					return FileId{};
			}

			const FileId id = m_Files.Add(full, std::move(text));
			if (!id)
				return FileId{};

			isSystemDir = isSys;
			return id;
		};

		if (!system)
		{
			const std::filesystem::path& owner = m_Files.Path(from);
			if (!owner.empty())
			{
				const FileId id = try_dir(owner.parent_path(), false);
				if (id)
					return id;
			}
		}

		for (const auto& dir : m_Config.includeDirs)
		{
			const FileId id = try_dir(dir, false);
			if (id)
				return id;
		}

		for (const auto& dir : m_Config.systemDirs)
		{
			const FileId id = try_dir(dir, true);
			if (id)
				return id;
		}

		return FileId{};
	}

	void Preprocessor::HandleInclude(FileId from, const Directive& d, int depth, PPResult& out)
	{
		std::u32string spec = d.includeText;
		bool system = d.includeIsSystem;

		if (spec.empty())
		{
			std::vector<ExpandedToken> in;
			in.reserve(d.args.size());
			for (const Token& t : d.args)
			{
				ExpandedToken e;
				e.token = t;
				e.text = Lexer::TextOf(d.text, t);
				in.push_back(e);
			}

			std::vector<ExpandedToken> ex;
			m_Macros.ExpandPrepared(std::move(in), ex, out.notes);

			for (const auto& e : ex)
				spec.append(e.text);

			if (!spec.empty() && spec.front() == U'"')
			{
				const std::size_t close = spec.find(U'"', 1);
				if (close == std::u32string::npos)
					return;
				spec = spec.substr(1, close - 1);
				system = false;
			}
			else if (!spec.empty() && spec.front() == U'<')
			{
				const std::size_t close = spec.find(U'>', 1);
				if (close == std::u32string::npos)
					return;
				spec = spec.substr(1, close - 1);
				system = true;
			}
			else
			{
				return;
			}
		}

		bool isSystemDir = false;
		const FileId target = ResolveInclude(from, spec, system, isSystemDir);

		if (!target)
		{
			PPNote n;
			n.file = from;
			n.line = d.line;
			n.message = U"include not found: ";
			n.message.append(spec);
			out.notes.push_back(std::move(n));
			return;
		}

		out.includes.emplace_back(from, target);

		if (isSystemDir)
			++out.stats.systemIncludes;
		else
			++out.stats.includes;

		if (isSystemDir || m_Config.mode == PPMode::IncludesOnly || !m_Config.followIncludes)
			return;

		ProcessFile(target, depth + 1, out);
	}

	void Preprocessor::ProcessFile(FileId id, int depth, PPResult& out)
	{
		if (!id)
			return;

		if (depth > static_cast<int>(m_Config.maxIncludeDepth))
		{
			PPNote n;
			n.file = id;
			n.message = U"include depth limit";
			out.notes.push_back(std::move(n));
			return;
		}

		for (const FileId s : m_Stack)
		{
			if (s == id)
			{
				PPNote n;
				n.file = id;
				n.message = U"include cycle";
				out.notes.push_back(std::move(n));
				return;
			}
		}

		FileState& state = m_FileState[id.value];

		if (state.once)
		{
			++out.stats.filesSkipped;
			return;
		}

		if (!state.guard.empty() && m_Macros.Find(state.guard))
		{
			++out.stats.filesSkipped;
			return;
		}

		const std::u32string_view text = m_Files.Text(id);
		const std::vector<Token> toks = Lexer::Tokenize(text);

		if (state.guard.empty())
			ScanGuard(toks, text, state);

		if (!state.guard.empty() && m_Macros.Find(state.guard))
		{
			++out.stats.filesSkipped;
			return;
		}

		++out.stats.filesRead;
		out.files.push_back(id);
		m_Stack.push_back(id);

		std::vector<CondState>		conds;
		std::vector<ExpandedToken>	pending;

		auto flush = [&]()
		{
			if (pending.empty())
				return;

			if (m_Config.expandTokens)
			{
				std::vector<ExpandedToken> ex;
				m_Macros.ExpandPrepared(pending, ex, out.notes);
				for (auto& e : ex)
					out.tokens.push_back(std::move(e));
			}
			else
			{
				for (auto& e : pending)
					out.tokens.push_back(std::move(e));
			}

			pending.clear();
		};

		for (const Token& t : toks)
		{
			if (t.kind == TokenKind::EndOfFile)
				break;
			if (t.kind == TokenKind::Comment)
				continue;

			if (t.kind != TokenKind::Preprocessor)
			{
				if (m_Config.mode == PPMode::Full && Active(conds))
				{
					ExpandedToken e;
					e.token = t;
					e.token.fileId = id.value;
					e.text = Lexer::TextOf(text, t);
					pending.push_back(e);
				}
				continue;
			}

			flush();

			++out.stats.directives;

			const Directive d = ParseDirective(text, t, id);

			switch (d.kind)
			{
			case DirectiveKind::If:
			case DirectiveKind::Ifdef:
			case DirectiveKind::Ifndef:
			{
				CondState cs;
				cs.parentActive = Active(conds);
				cs.active = cs.parentActive && EvalDirective(d, out);
				cs.taken = cs.active;
				conds.push_back(cs);
				break;
			}
			case DirectiveKind::Elif:
			{
				if (conds.empty())
					break;
				CondState& cs = conds.back();
				if (!cs.parentActive || cs.taken)
				{
					cs.active = false;
					break;
				}
				cs.active = EvalDirective(d, out);
				cs.taken = cs.active;
				break;
			}
			case DirectiveKind::Else:
			{
				if (conds.empty())
					break;
				CondState& cs = conds.back();
				cs.active = cs.parentActive && !cs.taken;
				cs.taken = true;
				break;
			}
			case DirectiveKind::Endif:
			{
				if (!conds.empty())
					conds.pop_back();
				break;
			}
			case DirectiveKind::Define:
			{
				if (Active(conds))
					m_Macros.Define(d);
				break;
			}
			case DirectiveKind::Undef:
			{
				if (Active(conds))
					m_Macros.Undef(d.macroName);
				break;
			}
			case DirectiveKind::Pragma:
			{
				if (Active(conds) && !d.args.empty() && Lexer::TextOf(d.text, d.args[0]) == U"once")
					state.once = true;
				break;
			}
			case DirectiveKind::Error:
			{
				if (Active(conds))
				{
					PPNote n;
					n.file = id;
					n.line = d.line;
					n.message = U"#error";
					out.notes.push_back(std::move(n));
				}
				break;
			}
			case DirectiveKind::Include:
			{
				if (Active(conds))
					HandleInclude(id, d, depth, out);
				break;
			}
			default:
				break;
			}
		}

		flush();

		m_Stack.pop_back();
	}
}
