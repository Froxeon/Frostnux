#include "fxpch.h"
#include "CodeEditor.h"
#include "Frostnux/ProjectService/TextBuffer.h"
#include "Frostnux/ProjectService/SymbolIndex.h"
#include "../uiLayer.h"
#include "CodeEditorInternal.h"
#include <glad/glad.h>

namespace Frostnux {

	using namespace detail;

	void CodeEditor::ClearDiagnostics()
	{
		m_Diags.clear();
		m_DiagCounts.clear();
	}

	const std::string& CodeEditor::cachedNormPath(const std::string& raw) const
	{
		auto it = m_NormPathCache.find(raw);
		if (it != m_NormPathCache.end()) return it->second;
		return m_NormPathCache.emplace(raw, normalizeDiagPath(raw)).first->second;
	}

	void CodeEditor::SetDiagnostics(const std::vector<Diagnostic>& diags)
	{
		m_Diags.clear();
		m_DiagCounts.clear();

		for (const auto& d : diags)
		{
			if (d.file.empty() || d.line <= 0) continue;
			if (d.severity == DiagnosticSeverity::Note) continue;

			LineDiag ld;
			ld.line = d.line;
			ld.column = d.column > 0 ? d.column : 1;
			ld.isError = (d.severity == DiagnosticSeverity::Error);

			m_Diags[cachedNormPath(d.file.string())].push_back(ld);
		}

		for (auto& [path, list] : m_Diags)
		{
			std::sort(list.begin(), list.end(), [](const LineDiag& a, const LineDiag& b)
				{
					if (a.line != b.line) return a.line < b.line;
					return a.column < b.column;
				});

			int errs = 0;
			for (const auto& d : list)
				if (d.isError) ++errs;

			m_DiagCounts[path] = { errs, static_cast<int>(list.size()) };
		}
	}

	int CodeEditor::DiagnosticCountFor(const std::string& path, bool errorsOnly) const
	{
		if (path.empty()) return 0;

		auto it = m_DiagCounts.find(cachedNormPath(path));
		if (it == m_DiagCounts.end()) return 0;

		return errorsOnly ? it->second.first : it->second.second;
	}

	void CodeEditor::drawDiagnosticUnderlines(Tab& t, float textX, float textY, float textH, const std::string& normPath)
	{
		auto it = m_Diags.find(normPath);
		if (it == m_Diags.end() || it->second.empty()) return;

		const auto& list = it->second;

		const int firstRow = std::max(0, static_cast<int>(t.scrollY / m_LineHeight));
		const int visRows = static_cast<int>(textH / m_LineHeight) + 2;
		const int totalRows = visualRowCount(t);

		for (int row = firstRow; row < std::min(totalRows, firstRow + visRows); ++row)
		{
			const int line = visualRowToLine(t, row);          // 0-based
			const int line1 = line + 1;

			auto begin = std::lower_bound(list.begin(), list.end(), line1,
				[](const LineDiag& d, int v) { return d.line < v; });
			if (begin == list.end() || begin->line != line1) continue;
			auto end = std::upper_bound(begin, list.end(), line1,
				[](int v, const LineDiag& d) { return v < d.line; });

			const float y = textY + static_cast<float>(row) * m_LineHeight - static_cast<float>(t.scrollY);

			const auto text = t.buffer.line(line);
			const int textLen = static_cast<int>(text.size());

			for (auto di = begin; di != end; ++di)
			{
				const int start = byteColumnToIndex(text, di->column);
				int stop = start;
				while (stop < textLen && text[stop] != U' ' && text[stop] != U'\t' && text[stop] != U',' && text[stop] != U')' && text[stop] != U';')
					++stop;
				if (stop <= start) stop = std::min(start + 1, textLen);

				const float x0 = textX - static_cast<float>(t.scrollX) + colToX(t, line, start);
				const float x1 = textX - static_cast<float>(t.scrollX) + colToX(t, line, stop);
				if (x1 - x0 < 2.0f) continue;

				const Color c = di->isError ? Color{ 0.95f, 0.30f, 0.30f, 1.0f } : Color{ 0.95f, 0.72f, 0.25f, 1.0f };
				m_Renderer->drawRect(x0, y + m_LineHeight - 4.0f, x1 - x0, 1.5f, c);
			}
		}
	}

}
