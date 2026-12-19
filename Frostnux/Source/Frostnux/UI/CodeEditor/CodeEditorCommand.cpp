#include "fxpch.h"
#include "CodeEditor.h"
#include "Frostnux/ProjectService/TextBuffer.h"
#include "Frostnux/ProjectService/SymbolIndex.h"
#include "../uiLayer.h"
#include "CodeEditorInternal.h"
#include <glad/glad.h>

namespace Frostnux {

	using namespace detail;

	namespace
	{
		CompletionKind KindOfDecl(Language::SymbolKind kind)
		{
			using K = Language::SymbolKind;

			switch (kind)
			{
			case K::Function:
			case K::Method:			return CompletionKind::Function;
			case K::Type:			return CompletionKind::Class;
			case K::Struct:			return CompletionKind::Struct;
			case K::Enum:			return CompletionKind::Enum;
			case K::Enumerator:		return CompletionKind::EnumValue;
			case K::Namespace:		return CompletionKind::Namespace;
			case K::Module:			return CompletionKind::Namespace;
			case K::Alias:			return CompletionKind::Type;
			case K::Field:			return CompletionKind::Member;
			default:				return CompletionKind::Member;
			}
		}
	}

	void CodeEditor::placeCompletionPopup(Tab& t, int replaceStart)
	{
		const Position cur = t.selection.active();

		const float lineY = m_vpY + m_TabBarH + static_cast<float>(cur.line) * m_LineHeight - static_cast<float>(t.scrollY);
		const float caretX = m_vpX + m_GutterWidth + colToX(t, cur.line, replaceStart) - static_cast<float>(t.scrollX);

		m_Comp.popupX = caretX;
		m_Comp.popupY = lineY + m_LineHeight;
	}

	bool CodeEditor::tryMemberCompletion(Tab& t, Position cur)
	{
		if (!m_ProjectIndex || t.path.empty() || !m_ProjectIndex->IsIndexed(t.path))
			return false;

		const std::u32string text = textOf(t.buffer);
		const std::size_t caret = offsetOf(t.buffer, cur);

		std::u32string target;
		std::u32string prefix;

		if (Semantic::ParseMemberAccess(text, caret, target, prefix) == Semantic::MemberAccessKind::None || target.empty())
			return false;

		if (!m_ProjectIndex->IndexFileBodies(t.path, text))
			return false;

		const std::vector<Semantic::CompletionItem> found = m_ProjectIndex->CompleteMembers(t.path, text, caret);

		if (found.empty())
			return false;

		if (found.size() == 1 && found.front().name == prefix)
			return false;

		std::vector<CompletionItem> items;
		items.reserve(found.size());

		for (const auto& f : found)
		{
			CompletionItem item;
			item.label = f.name;
			item.insertText = f.name;
			item.detail = f.detail;
			item.kind = KindOfDecl(f.kind);
			items.push_back(std::move(item));
		}

		m_Comp.active = true;
		m_Comp.items = std::move(items);
		m_Comp.selected = 0;
		m_Comp.replaceStart = static_cast<int>(caret - prefix.size());
		m_Comp.replaceEnd = static_cast<int>(caret);

		placeCompletionPopup(t, m_Comp.replaceStart);

		return true;
	}

	void CodeEditor::appendProjectSymbols(Tab& t, const std::u32string& prefix, std::vector<CompletionItem>& items)
	{
		if (!m_ProjectIndex || t.path.empty() || prefix.empty())
			return;

		const std::vector<Semantic::CompletionItem> found = m_ProjectIndex->CompleteSymbols(t.path, prefix, 48);

		for (const auto& f : found)
		{
			bool exists = false;

			for (const auto& item : items)
			{
				if (item.label == f.name)
				{
					exists = true;
					break;
				}
			}

			if (exists)
				continue;

			CompletionItem item;
			item.label = f.name;
			item.insertText = f.name;
			item.detail = f.detail;
			item.kind = KindOfDecl(f.kind);
			items.push_back(std::move(item));
		}
	}

	std::u32string CodeEditor::wordPrefixAt(const Tab& t, Position cur) const
	{
		if (cur.line < 0 || cur.line >= t.buffer.lineCount())
			return {};

		const std::u32string_view line = t.buffer.line(cur.line);

		if (cur.col < 0 || cur.col > static_cast<int>(line.size()))
			return {};

		std::size_t start = static_cast<std::size_t>(cur.col);
		const std::size_t end = start;

		while (start > 0 && isWordChar(line[start - 1]))
			--start;

		return std::u32string(line.substr(start, end - start));
	}

	bool CodeEditor::atMemberContext(const Tab& t, Position cur) const
	{
		if (cur.line < 0 || cur.line >= t.buffer.lineCount())
			return false;

		const std::u32string_view line = t.buffer.line(cur.line);

		if (cur.col < 0 || cur.col > static_cast<int>(line.size()))
			return false;

		int p = cur.col;

		while (p > 0 && isWordChar(line[static_cast<std::size_t>(p) - 1]))
			--p;

		--p;

		while (p >= 0)
		{
			const char32_t c = line[static_cast<std::size_t>(p)];

			if (c != U' ' && c != U'\t')
				break;

			--p;
		}

		if (p < 0)
			return false;

		const char32_t c = line[static_cast<std::size_t>(p)];

		if (c == U'.')
			return true;

		if (c == U'>' && p >= 1 && line[static_cast<std::size_t>(p) - 1] == U'-')
			return true;

		if (c == U':' && p >= 1 && line[static_cast<std::size_t>(p) - 1] == U':')
			return true;

		return false;
	}

	void CodeEditor::triggerCompletion(bool force)
	{
		Tab* t = activeTab();
		if (!t) return;

		if (!t->selection.empty()) { cancelCompletion(); return; }

		const Position cur = t->selection.active();

		if (tryMemberCompletion(*t, cur))
			return;

		const bool memberCtx = atMemberContext(*t, cur);

		CompletionResult r = m_Completion.complete(t->buffer, t->symbols, cur, force, t->language);

		std::u32string prefix;

		if (r.valid)
		{
			const std::u32string text = textOf(t->buffer);
			const std::size_t start = static_cast<std::size_t>(r.replaceStart);
			const std::size_t end = static_cast<std::size_t>(r.replaceEnd);

			if (start <= end && end <= text.size())
				prefix.assign(text, start, end - start);
		}
		else if (!memberCtx)
		{
			prefix = wordPrefixAt(*t, cur);
		}

		const std::size_t prefixSize = prefix.size();

		if (!prefix.empty() && !memberCtx && (force ? prefixSize >= 1 : prefixSize >= 2))
			appendProjectSymbols(*t, prefix, r.items);

		if (r.items.empty())
		{
			cancelCompletion();
			return;
		}

		if (r.items.size() == 1)
		{
			if (r.items.front().label.size() == prefixSize && r.items.front().label == r.items.front().insertText)
			{
				cancelCompletion();
				return;
			}
		}

		const int caret = static_cast<int>(offsetOf(t->buffer, cur));

		m_Comp.active = true;
		m_Comp.items = std::move(r.items);
		m_Comp.selected = 0;
		m_Comp.replaceStart = r.valid ? r.replaceStart : caret - static_cast<int>(prefixSize);
		m_Comp.replaceEnd = r.valid ? r.replaceEnd : caret;

		placeCompletionPopup(*t, m_Comp.replaceStart);
	}
	void CodeEditor::cancelCompletion()
	{
		m_Comp.active = false;
		m_Comp.items.clear();
		m_Comp.selected = 0;
	}

	void CodeEditor::moveCompletion(int dir)
	{
		if (!m_Comp.active || m_Comp.items.empty()) return;
		const int n = static_cast<int>(m_Comp.items.size());
		m_Comp.selected = ((m_Comp.selected + dir) % n + n) % n;
	}

	void CodeEditor::acceptCompletion()
	{
		Tab* t = activeTab();
		if (!t || !m_Comp.active || m_Comp.items.empty())
		{
			cancelCompletion();
			return;
		}

		const auto& item = m_Comp.items[m_Comp.selected];
		const Position cur = t->selection.active();

		Position from { cur.line, m_Comp.replaceStart };
		Position to { cur.line, m_Comp.replaceEnd };
		applyEdit(*t, from, to, item.insertText);

		cancelCompletion();
	}

	void CodeEditor::doCopy(Tab& t)
	{
		if (t.selection.empty()) return;
		if (!m_SetClipboard) return;

		const std::u32string txt = t.buffer.getText(t.selection.start(), t.selection.end());
		if (txt.empty()) return;

		m_SetClipboard(u32_to_utf8(txt));
	}

	void CodeEditor::doCut(Tab& t)
	{
		if (t.selection.empty()) return;
		doCopy(t);
		deleteSelection(t);
	}

	void CodeEditor::doPaste(Tab& t)
	{
		if (!m_GetClipboard) return;

		const std::string utf8 = m_GetClipboard();
		if (utf8.empty()) return;

		std::u32string raw = utf8_to_u32(utf8);

		std::u32string text;
		text.reserve(raw.size());
		for (size_t i = 0; i < raw.size(); ++i)
		{
			if (raw[i] == U'\r')
			{
				if (i + 1 < raw.size() && raw[i + 1] == U'\n')
					continue;
				text += U'\n';
			}
			else
			{
				text += raw[i];
			}
		}

		std::u32string cleaned;
		cleaned.reserve(text.size());
		for (char32_t c : text)
		{
			if (c == U'\n' || c == U'\t') { cleaned += c; continue; }
			if (c < 32) continue;
			cleaned += c;
		}

		if (cleaned.empty()) return;
		insertText(t, cleaned);
	}

	NavLocation CodeEditor::captureNavLocation()
	{
		NavLocation loc;
		Tab* t = activeTab();
		if (!t) return loc;
		loc.tab = t;
		loc.pos = t->selection.active();
		loc.scrollX = t->scrollX;
		loc.scrollY = t->scrollY;
		return loc;
	}

	void CodeEditor::goToDefinition()
	{
		Tab* t = activeTab();
		if (!t) return;

		const Position cursor = t->selection.active();
		auto line = t->buffer.line(cursor.line);
		if (line.empty()) return;

		int s = std::clamp(cursor.col, 0, static_cast<int>(line.size()));
		int e = s;
		while (s > 0 && CompletionEngine::isIdentifierChar(line[static_cast<size_t>(s) - 1])) --s;
		while (e < static_cast<int>(line.size()) && CompletionEngine::isIdentifierChar(line[e])) ++e;
		if (s == e) return;

		const std::u32string name(line.substr(s, e - s));

		if (const Symbol* sym = t->symbols.findSymbolAnywhere(name))
		{
			jumpTo(t, sym->line, sym->col);
			return;
		}

		if (m_ProjectIndex && !t->path.empty() && m_ProjectIndex->IsIndexed(t->path))
		{
			const auto decls = m_ProjectIndex->FindDefinitions(name, t->path, 8);
			if (!decls.empty())
			{
				const SymbolLocation& hit = decls.front();
				if (gotoFileLocation(hit.path, static_cast<int>(hit.line), static_cast<int>(hit.column)))
					return;
			}

			auto matches = m_ProjectIndex->FindSymbol(name, t->path, 8);
			if (!matches.empty())
			{
				const SymbolMatch& m = matches[0];
				if (gotoFileLocation(m.filePath, m.symbol->line, m.symbol->col))
					return;
			}
		}

		for (auto& other : m_Tabs)
		{
			if (other.get() == t) continue;
			if (const Symbol* sym = other->symbols.findSymbolAnywhere(name))
			{
				jumpTo(other.get(), sym->line, sym->col);
				return;
			}
		}
	}

	bool CodeEditor::gotoFileLocation(const std::string& path, int line, int col)
	{
		if (path.empty())
			return false;

		if (Tab* target = FindTabByPath(path))
		{
			jumpTo(target, line, col);
			return true;
		}

		Tab* from = activeTab();
		if (!from)
			return false;

		const Position cursor = from->selection.active();

		NavLocation entry;
		entry.tab = from;
		entry.pos = cursor;
		entry.scrollX = from->scrollX;
		entry.scrollY = from->scrollY;
		m_Nav.push(entry);

		Tab* target = openFile(path);
		if (!target)
			return false;

		Position p{ line, col };
		p = target->buffer.clamp(p);
		target->selection.clear(p);
		target->desiredCol = p.col;
		ensureCursorVisible(*target);

		m_Nav.push(captureNavLocation());
		return true;
	}

	Tab* CodeEditor::FindTabByPath(const std::string& path)
	{
		if (path.empty()) return nullptr;
		for (auto& t : m_Tabs)
		{
			if (t->path == path) return t.get();
		}
		return nullptr;
	}

	void CodeEditor::navBack()
	{
		NavLocation target;
		if (!m_Nav.back(captureNavLocation(), target)) return;
		if (!target.tab) return;

		for (int i = 0; i < static_cast<int>(m_Tabs.size()); ++i)
		{
			if (m_Tabs[i].get() == target.tab)
			{
				m_Active = i;
				break;
			}
		}

		target.tab->selection.clear(target.pos);
		target.tab->desiredCol = target.pos.col;
		target.tab->scrollX = target.scrollX;
		target.tab->scrollY = target.scrollY;
		ensureCursorVisible(*target.tab);
	}

	void CodeEditor::navForward()
	{
		NavLocation target;
		if (!m_Nav.forward(captureNavLocation(), target)) return;
		if (!target.tab) return;

		for (int i = 0; i < static_cast<int>(m_Tabs.size()); ++i)
		{
			if (m_Tabs[i].get() == target.tab)
			{
				m_Active = i;
				break;
			}
		}

		target.tab->selection.clear(target.pos);
		target.tab->desiredCol = target.pos.col;
		target.tab->scrollX = target.scrollX;
		target.tab->scrollY = target.scrollY;
		ensureCursorVisible(*target.tab);
	}

	void CodeEditor::jumpToMatchingBrace(Tab& t, bool forward)
	{
		const Position cur = t.selection.active();
		auto line = t.buffer.line(cur.line);
		if (cur.col >= static_cast<int>(line.size())) return;

		const char32_t c = line[cur.col];

		char32_t open = 0, close = 0;
		if (forward)
		{
			if (c == U'{') { open = U'{'; close = U'}'; }
			else if (c == U'(') { open = U'('; close = U')'; }
			else if (c == U'[') { open = U'['; close = U']'; }
			else return;
		}
		else
		{
			if (c == U'}') { open = U'{'; close = U'}'; }
			else if (c == U')') { open = U'('; close = U')'; }
			else if (c == U']') { open = U'['; close = U']'; }
			else return;
		}

		const int lineCount = t.buffer.lineCount();
		int depth = 0;

		if (forward)
		{
			for (int l = cur.line; l < lineCount; ++l)
			{
				auto ln = t.buffer.line(l);
				const int startCol = (l == cur.line) ? cur.col : 0;
				for (int i = startCol; i < static_cast<int>(ln.size()); ++i)
				{
					if (ln[i] == open)  ++depth;
					else if (ln[i] == close)
					{
						--depth;
						if (depth == 0)
						{
							t.selection.clear(Position{ l, i });
							t.desiredCol = i;
							ensureCursorVisible(t);
							return;
						}
					}
				}
			}
		}
		else
		{
			for (int l = cur.line; l >= 0; --l)
			{
				auto ln = t.buffer.line(l);
				const int startCol = (l == cur.line) ? std::min(cur.col, static_cast<int>(ln.size()) - 1) : static_cast<int>(ln.size()) - 1;
				for (int i = startCol; i >= 0; --i)
				{
					if (ln[i] == close) ++depth;
					else if (ln[i] == open)
					{
						--depth;
						if (depth == 0)
						{
							t.selection.clear(Position{ l, i });
							t.desiredCol = i;
							ensureCursorVisible(t);
							return;
						}
					}
				}
			}
		}
	}

	void CodeEditor::updateReferenceHighlights(Tab& t)
	{
		const Position cur = t.selection.active();
		const uint64_t rev = t.buffer.revision();

		auto line = t.buffer.line(cur.line);

		int s = std::clamp(cur.col, 0, static_cast<int>(line.size()));
		int e = s;
		while (s > 0 && CompletionEngine::isIdentifierChar(line[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(s) - 1])) --s;
		while (e < static_cast<int>(line.size()) && CompletionEngine::isIdentifierChar(line[e])) ++e;

		const bool hasWord = (s != e && e - s >= 2);
		std::u32string name;
		if (hasWord)
			name.assign(line.substr(s, static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(e) - s));

		if (m_LastRefBuf == &t.buffer && m_LastRefRev == rev && m_LastRefWord == name)
			return;

		m_LastRefBuf = &t.buffer;
		m_LastRefScanPos = cur;
		m_LastRefRev = rev;
		m_LastRefWord = name;

		constexpr size_t kMaxOccurrences = 500;

		m_RefHighlight.occurrences.clear();
		m_RefHighlight.active = false;

		if (!hasWord) return;

		const int lineCount = t.buffer.lineCount();
		for (int i = 0; i < lineCount; ++i)
		{
			auto l = t.buffer.line(i);
			const int len = static_cast<int>(l.size());
			int j = 0;
			while (j < len)
			{
				if (!CompletionEngine::isIdentifierChar(l[j])) { ++j; continue; }
				const int a = j;
				while (j < len && CompletionEngine::isIdentifierChar(l[j])) ++j;
				if (static_cast<int>(name.size()) == j - a && std::u32string_view(l).substr(a, static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(j) - a) == name)
				{
					if (m_RefHighlight.occurrences.size() < kMaxOccurrences)
						m_RefHighlight.occurrences.push_back({ i, { a, j } });
				}
			}

			if (m_RefHighlight.occurrences.size() >= kMaxOccurrences)
				break;
		}

		if (m_RefHighlight.occurrences.size() > 1)
			m_RefHighlight.active = true;
		else
			m_RefHighlight.occurrences.clear();
	}

	bool CodeEditor::saveTab(Tab& t, bool saveAs)
	{
		std::string path = t.path;

		if (saveAs || path.empty())
		{
			if (!m_SaveAsDialog) return false;
			path = m_SaveAsDialog();
			if (path.empty()) return false;

			t.path = path;
			const size_t slash = path.find_last_of("/\\");
			const std::string base = (slash == std::string::npos)
				? path : path.substr(slash + 1);
			t.title = utf8_to_u32(base);
		}

		std::string out;
		out.reserve(1024);
		if (t.bom) out += "\xEF\xBB\xBF";
		const char* lineSep = t.crlf ? "\r\n" : "\n";
		const int n = t.buffer.lineCount();
		for (int i = 0; i < n; ++i)
		{
			out += t.bytePreserved ? u32_to_bytes(t.buffer.line(i)) : u32_to_utf8(t.buffer.line(i));
			if (i + 1 < n) out += lineSep;
		}

		const std::filesystem::path target(path);
		std::filesystem::path tmp = target;
		tmp += ".tmp";

		{
			std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
			if (!file) return false;
			file.write(out.data(), static_cast<std::streamsize>(out.size()));
			file.flush();
			if (!file)
			{
				std::error_code rmEc;
				std::filesystem::remove(tmp, rmEc);
				return false;
			}
		}

		std::error_code renameEc;
		std::filesystem::rename(tmp, target, renameEc);
		if (renameEc)
		{
			std::error_code rmEc;
			std::filesystem::remove(tmp, rmEc);
			return false;
		}

		t.dirty = false;

		if (m_ProjectIndex && !path.empty())
			m_ProjectIndex->IndexFile(path);

		if (m_OnFileSaved && !path.empty())
			m_OnFileSaved(path);

		return true;
	}

	void CodeEditor::jumpTo(Tab* target, int line, int col)
	{
		if (!target) return;

		m_Nav.push(captureNavLocation());

		for (int i = 0; i < static_cast<int>(m_Tabs.size()); ++i)
		{
			if (m_Tabs[i].get() == target)
			{
				m_Active = i;
				break;
			}
		}

		Position p { line, col };
		p = target->buffer.clamp(p);
		target->selection.clear(p);
		target->desiredCol = p.col;
		ensureCursorVisible(*target);

		m_Nav.push(captureNavLocation());
	}

}
