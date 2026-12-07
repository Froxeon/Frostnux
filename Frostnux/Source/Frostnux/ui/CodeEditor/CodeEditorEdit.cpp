#include "fxpch.h"
#include "CodeEditor.h"
#include "TextBuffer.h"
#include "SymbolIndex.h"
#include "../uiLayer.h"
#include "CodeEditorInternal.h"
#include <glad/glad.h>

namespace Frostnux {

	using namespace detail;

	void CodeEditor::applyEdit(Tab& t, Position from, Position to, std::u32string_view text) const
	{
		from = t.buffer.clamp(from);
		to = t.buffer.clamp(to);
		if (to < from) std::swap(from, to);

		Edit ed;
		ed.from = from;
		ed.to = to;
		ed.removed = t.buffer.getText(from, to);
		ed.inserted = std::u32string(text);

		float oldMax = 0.0f;
		{
			const int oldLast = std::min(to.line, t.buffer.lineCount() - 1);
			for (int i = from.line; i <= oldLast; ++i)
				oldMax = std::max(oldMax, m_Renderer->measureText(t.buffer.line(i), m_CharScale));
		}

		t.buffer.erase(from, to);
		t.buffer.insert(from, text);

		const Position after = t.buffer.advance(from, text);
		t.selection.clear(after);
		t.desiredCol = after.col;
		t.dirty = true;

		{
			float newMax = 0.0f;
			const int newLast = std::min(after.line, t.buffer.lineCount() - 1);
			for (int i = from.line; i <= newLast; ++i)
				newMax = std::max(newMax, m_Renderer->measureText(t.buffer.line(i), m_CharScale));

			if (static_cast<double>(oldMax) >= t.longestWidth - 0.5)
				t.longestDirty = true;
			else
				t.longestWidth = std::max(t.longestWidth, static_cast<double>(newMax));
		}

		t.undo.push(std::move(ed));

		const bool structural = text.find(U'\n') != std::u32string_view::npos || ed.removed.find(U'\n') != std::u32string::npos;

		if (structural)
		{
			t.highlighter.markAllDirty();
		}
		else
		{
			t.highlighter.markDirty(from.line, after.line);
		}

		t.markSymbolsDirty(m_CurrentTime);
	}

	void CodeEditor::insertText(Tab& t, std::u32string_view text)
	{
		if (text.empty()) return;
		if (!t.selection.empty())
		{
			applyEdit(t, t.selection.start(), t.selection.end(), text);
		}
		else
		{
			const Position p = t.selection.active();
			applyEdit(t, p, p, text);
		}
	}

	void CodeEditor::deleteSelection(Tab& t)
	{
		if (t.selection.empty()) return;
		applyEdit(t, t.selection.start(), t.selection.end(), U"");
	}

	void CodeEditor::backspace(Tab& t)
	{
		if (!t.selection.empty()) { deleteSelection(t); return; }

		const Position p = t.selection.active();
		if (p.line == 0 && p.col == 0) return;

		if (p.col > 0)
		{
			auto line = t.buffer.line(p.line);
			if (p.col < static_cast<int>(line.size()))
			{
				const char32_t before = line[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(p.col) - 1];
				const char32_t after = line[p.col];

				const bool pair = (before == U'(' && after == U')') || (before == U'[' && after == U']') || (before == U'{' && after == U'}') || (before == U'"' && after == U'"') || (before == U'\'' && after == U'\'');

				if (pair)
				{
					Position start{ p.line, p.col - 1 };
					Position end{ p.line, p.col + 1 };
					applyEdit(t, start, end, U"");
					return;
				}
			}
		}

		Position start;
		if (p.col == 0)
			start = Position { p.line - 1, static_cast<int>(t.buffer.line(p.line - 1).size()) };
		else
			start = Position { p.line, p.col - 1 };
		applyEdit(t, start, p, U"");
	}

	void CodeEditor::deleteForward(Tab& t)
	{
		if (!t.selection.empty()) { deleteSelection(t); return; }
		const Position p = t.selection.active();
		const auto l = t.buffer.line(p.line);

		Position end;
		if (p.col < static_cast<int>(l.size()))		end = Position{ p.line, p.col + 1 };
		else if (p.line + 1 < t.buffer.lineCount())	end = Position{ p.line + 1, 0 };
		else return;
		applyEdit(t, p, end, U"");
	}

	void CodeEditor::newline(Tab& t)
	{
		if (!t.selection.empty())
		{
			deleteSelection(t);
		}

		const Position cur = t.selection.active();
		const auto line = t.buffer.line(cur.line);

		std::u32string indent;
		for (char32_t c : line)
		{
			if (c == U' ' || c == U'\t') indent += c;
			else break;
		}

		int back = cur.col - 1;
		while (back >= 0 && (line[back] == U' ' || line[back] == U'\t')) --back;
		if (back >= 0 && line[back] == U'{')
		{
			indent += U"    ";
		}

		int fwd = cur.col;
		while (fwd < static_cast<int>(line.size()) && (line[fwd] == U' ' || line[fwd] == U'\t')) ++fwd;
		if (fwd < static_cast<int>(line.size()) && line[fwd] == U'}')
		{
			if (indent.size() >= 4) indent.resize(indent.size() - 4);
		}

		std::u32string text = U"\n";
		text += indent;
		insertText(t, text);
	}

	void CodeEditor::tabKey(Tab& t, bool shift)
	{
		const int delta = shift ? -1 : 1;

		if (t.selection.empty())
		{
			if (!shift)
			{
				insertText(t, U"    ");
				return;
			}

			indentLines(t, t.selection.active().line, t.selection.active().line, -1);
			return;
		}

		const Position s = t.selection.start();
		const Position e = t.selection.end();
		indentLines(t, s.line, e.line, delta);
	}

	void CodeEditor::indentLines(Tab& t, int lineFrom, int lineTo, int delta)
	{
		if (lineFrom < 0 || lineTo < lineFrom) return;
		if (lineTo >= t.buffer.lineCount()) return;

		const bool hadSelection = !t.selection.empty();
		const int  origSelStartLine = t.selection.start().line;
		const int  origSelEndLine = t.selection.end().line;

		std::u32string newText;
		for (int i = lineFrom; i <= lineTo; ++i)
		{
			if (i > lineFrom) newText += U'\n';
			newText += applyIndent(t.buffer.line(i), delta);
		}

		Position from { lineFrom, 0 };
		Position to { lineTo, static_cast<int>(t.buffer.line(lineTo).size()) };

		applyEdit(t, from, to, newText);

		if (hadSelection)
		{
			Position newStart { origSelStartLine, 0 };
			Position newEnd { origSelEndLine, static_cast<int>(t.buffer.line(origSelEndLine).size()) };
			t.selection.set(newStart, newEnd);
		}
		else
		{
			const Position cur = t.selection.active();
			const int newLen = static_cast<int>(t.buffer.line(cur.line).size());
			t.selection.clear(Position{ cur.line, std::min(cur.col, newLen) });
			t.desiredCol = t.selection.active().col;
		}
	}

	void CodeEditor::moveCursor(Tab& t, Position p, bool selecting)
	{
		p = t.buffer.clamp(p);
		if (selecting)	t.selection.setActive(p);
		else			t.selection.clear(p);
		t.desiredCol = p.col;
		ensureCursorVisible(t);
	}

	void CodeEditor::moveLeft(Tab& t, bool selecting, bool byWord)
	{
		Position p = t.selection.active();
		if (!selecting && !t.selection.empty())
		{
			moveCursor(t, t.selection.start(), false);
			return;
		}
		if (p.col > 0)
		{
			if (byWord)
			{
				const auto l = t.buffer.line(p.line);
				int c = p.col;
				while (c > 0 && !isWordChar(l[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(c) - 1])) --c;
				while (c > 0 && isWordChar(l[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(c) - 1])) --c;
				p.col = c;
			}
			else --p.col;
		}
		else if (p.line > 0)
		{
			--p.line;
			p.col = static_cast<int>(t.buffer.line(p.line).size());
		}
		moveCursor(t, p, selecting);
	}

	void CodeEditor::moveRight(Tab& t, bool selecting, bool byWord)
	{
		Position p = t.selection.active();
		if (!selecting && !t.selection.empty())
		{
			moveCursor(t, t.selection.end(), false);
			return;
		}
		const auto l = t.buffer.line(p.line);
		if (p.col < static_cast<int>(l.size()))
		{
			if (byWord)
			{
				int c = p.col;
				const int n = static_cast<int>(l.size());
				while (c < n && isWordChar(l[c])) ++c;
				while (c < n && !isWordChar(l[c])) ++c;
				p.col = c;
			}
			else ++p.col;
		}
		else if (p.line + 1 < t.buffer.lineCount())
		{
			++p.line;
			p.col = 0;
		}
		moveCursor(t, p, selecting);
	}

	void CodeEditor::moveUp(Tab& t, bool selecting)
	{
		Position p = t.selection.active();
		if (p.line > 0)
		{
			--p.line;
			const int len = static_cast<int>(t.buffer.line(p.line).size());
			p.col = std::min(t.desiredCol, len);
		}
		moveCursor(t, p, selecting);
		t.desiredCol = std::min(t.desiredCol, static_cast<int>(t.buffer.line(t.selection.active().line).size()));
	}

	void CodeEditor::moveDown(Tab& t, bool selecting)
	{
		Position p = t.selection.active();
		if (p.line + 1 < t.buffer.lineCount())
		{
			++p.line;
			const int len = static_cast<int>(t.buffer.line(p.line).size());
			p.col = std::min(t.desiredCol, len);
		}
		moveCursor(t, p, selecting);
		t.desiredCol = std::min(t.desiredCol,
			static_cast<int>(t.buffer.line(t.selection.active().line).size()));
	}

	void CodeEditor::moveHome(Tab& t, bool selecting, bool docStart)
	{
		Position p = t.selection.active();
		if (docStart) p = Position{ 0, 0 };
		else          p.col = 0;
		moveCursor(t, p, selecting);
	}

	void CodeEditor::moveEnd(Tab& t, bool selecting, bool docEnd)
	{
		Position p = t.selection.active();
		if (docEnd)
		{
			p.line = t.buffer.lineCount() - 1;
			p.col = static_cast<int>(t.buffer.line(p.line).size());
		}
		else
		{
			p.col = static_cast<int>(t.buffer.line(p.line).size());
		}
		moveCursor(t, p, selecting);
	}

	void CodeEditor::movePageUp(Tab& t, bool selecting)
	{
		Position p = t.selection.active();
		const int lines = std::max(1, static_cast<int>((m_vpH - m_TabBarH) / m_LineHeight));
		p.line = std::max(0, p.line - lines);
		p.col = std::min(p.col, static_cast<int>(t.buffer.line(p.line).size()));
		moveCursor(t, p, selecting);
	}

	void CodeEditor::movePageDown(Tab& t, bool selecting)
	{
		Position p = t.selection.active();
		const int lines = std::max(1, static_cast<int>((m_vpH - m_TabBarH) / m_LineHeight));
		p.line = std::min(t.buffer.lineCount() - 1, p.line + lines);
		p.col = std::min(p.col, static_cast<int>(t.buffer.line(p.line).size()));
		moveCursor(t, p, selecting);
	}

	void CodeEditor::doUndo(Tab& t)
	{
		if (!t.undo.canUndo()) return;
		Edit ed = t.undo.popUndo();

		const Position from = ed.from;
		const Position to = t.buffer.advance(from, ed.inserted);

		t.buffer.erase(from, to);
		t.buffer.insert(from, ed.removed);

		t.selection.clear(from);
		t.desiredCol = from.col;
		t.dirty = true;
		t.longestDirty = true;

		const int endLine = from.line + static_cast<int>(ed.removed.size()) + 1;
		const bool structural = ed.removed.find(U'\n') != std::u32string::npos || ed.inserted.find(U'\n') != std::u32string::npos;

		if (structural)	t.highlighter.markAllDirty();
		else			t.highlighter.markDirty(from.line, endLine);
	}

	void CodeEditor::doRedo(Tab& t)
	{
		if (!t.undo.canRedo()) return;
		Edit ed = t.undo.popRedo();

		const Position from = ed.from;
		const Position to = t.buffer.advance(from, ed.removed);

		t.buffer.erase(from, to);
		t.buffer.insert(from, ed.inserted);

		const Position after = t.buffer.advance(from, ed.inserted);
		t.selection.clear(after);
		t.desiredCol = after.col;
		t.dirty = true;
		t.longestDirty = true;

		const bool structural = ed.removed.find(U'\n') != std::u32string::npos || ed.inserted.find(U'\n') != std::u32string::npos;

		if (structural)	t.highlighter.markAllDirty();
		else			t.highlighter.markDirty(from.line, after.line);
	}

	void CodeEditor::toggleComment(Tab& t)
	{
		const int lineCount = t.buffer.lineCount();
		if (lineCount == 0) return;

		Position selStart, selEnd;
		const bool hadSelection = !t.selection.empty();
		if (hadSelection)
		{
			selStart = t.selection.start();
			selEnd = t.selection.end();
			if (selEnd.line > selStart.line && selEnd.col == 0)
				--selEnd.line;
		}
		else
		{
			selStart = selEnd = t.selection.active();
		}

		int startLine = std::clamp(selStart.line, 0, lineCount - 1);
		int endLine = std::clamp(selEnd.line, 0, lineCount - 1);
		if (endLine < startLine) std::swap(startLine, endLine);

		bool allCommented = true;
		for (int i = startLine; i <= endLine; ++i)
		{
			auto line = t.buffer.line(i);
			const int len = static_cast<int>(line.size());
			int j = 0;
			while (j < len && (line[j] == U' ' || line[j] == U'\t')) ++j;
			if (j + 1 >= len || line[j] != U'/' || line[static_cast<std::basic_string_view<char32_t, std::char_traits<char32_t>>::size_type>(j) + 1] != U'/')
			{
				allCommented = false;
				break;
			}
		}

		const Position from { startLine, 0 };
		const Position to { endLine, static_cast<int>(t.buffer.line(endLine).size()) };
		const std::u32string original = t.buffer.getText(from, to);

		std::u32string result;
		result.reserve(original.size() + static_cast<size_t>(endLine - startLine + 1) * 3);

		size_t lineStart = 0;
		for (size_t i = 0; i <= original.size(); ++i)
		{
			const bool isLineEnd = (i == original.size() || original[i] == U'\n');
			if (!isLineEnd) continue;

			std::u32string_view lineView(&original[lineStart], i - lineStart);

			if (allCommented)
			{
				int j = 0;
				const int len = static_cast<int>(lineView.size());
				while (j < len && (lineView[j] == U' ' || lineView[j] == U'\t')) ++j;
				result.append(lineView.substr(0, static_cast<size_t>(j)));
				int k = j + 2;
				if (k < len && lineView[k] == U' ') ++k;
				result.append(lineView.substr(static_cast<size_t>(k)));
			}
			else
			{
				result += U"// ";
				result.append(lineView);
			}

			if (i < original.size()) result += U'\n';
			lineStart = i + 1;
		}

		const Position origCursor = t.selection.active();

		applyEdit(t, from, to, result);

		if (hadSelection)
		{
			const int newEndLen = static_cast<int>(t.buffer.line(endLine).size());
			t.selection.set(Position { startLine, 0 }, Position { endLine, newEndLen });
			t.desiredCol = newEndLen;
		}
		else
		{
			const int line = std::clamp(origCursor.line, 0, t.buffer.lineCount() - 1);
			int col = origCursor.col;
			if (allCommented)	col = std::max(0, col - 3);
			else				col += 3;
			const int lineLen = static_cast<int>(t.buffer.line(line).size());
			col = std::min(col, lineLen);
			t.selection.clear(Position { line, col });
			t.desiredCol = col;
		}
	}

}
