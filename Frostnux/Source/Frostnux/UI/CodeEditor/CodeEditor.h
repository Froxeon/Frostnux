#include "Frostnux/Managers/FontManager.h"
#include "Frostnux/Managers/Theme.h"
#pragma once
#include "Tab.h"
#include "Frostnux/ProjectService/EditorFileState.h"
#include "Frostnux/BuildSystem/Diagnostic.h"

#include "Frostnux/Events/Event.h"
#include "Frostnux/Events/KeyEvent.h"
#include "Frostnux/Events/MouseEvent.h"

#include <vector>
#include <memory>
#include <string_view>
#include <functional>
#include <string>
#include <map>
#include <set>
#include <unordered_map>

#include "Completion.h"
#include "Navigation.h"
#include "Frostnux/ProjectService/ProjectIndex.h"

namespace Frostnux {

	class Renderer
	{
	public:
		virtual ~Renderer() = default;

		virtual float drawText(std::u32string_view text, float x, float y, float scale, Color color, FontStyle style = FontStyle::Regular) = 0;

		virtual void drawRect(float x, float y, float w, float h, Color color) = 0;

		virtual void drawLine(float x1, float y1, float x2, float y2, float thickness, Color color) = 0;

		[[nodiscard]] virtual float measureText(std::u32string_view text, float scale) const = 0;

		[[nodiscard]] virtual float advanceOf(char32_t c, float scale) const = 0;

		[[nodiscard]] virtual float lineHeight(float scale) const = 0;
	};

	class CodeEditor
	{
	public:
		explicit CodeEditor(Renderer* r) : m_Renderer(r) { UpdateTheme(); }
		~CodeEditor() = default;

		CodeEditor(const CodeEditor&) = delete;
		CodeEditor& operator=(const CodeEditor&) = delete;

		bool OnEvent(Event& e);

		Tab& addTab(const std::string& path = {});
		Tab* openFile(const std::string& path);
		void closeTab(int idx);
		void closeTabNow(int idx);
		[[nodiscard]] bool HasUnsavedChanges() const
		{
			for (const auto& t : m_Tabs)
				if (t->dirty) return true;
			return false;
		}
		void switchTab(int dir);
		Tab* activeTab();
		Tab& newFile(const std::string& title = "Untitled");
		[[nodiscard]] int activeIndex()	const { return m_Active; }
		[[nodiscard]] int tabCount()	const { return static_cast<int>(m_Tabs.size()); }
		[[nodiscard]] bool IsMouseCaptured() const;
		Tab* GetTab(int idx);

		void update(double dt, double now);
		void render(float x, float y, float w, float h);

		void SetProjectIndex(ProjectIndex* idx) { m_ProjectIndex = idx; }

		[[nodiscard]] EditorTheme& theme() { return m_Theme; }
		[[nodiscard]] const EditorTheme& theme() const { return m_Theme; }

		void SetClipboardFunctions(std::function<std::string()> getter, std::function<void(const std::string&)> setter)
		{
			m_GetClipboard = std::move(getter);
			m_SetClipboard = std::move(setter);
		}

		void SetSaveAsDialog(std::function<std::string()> fn)
		{
			m_SaveAsDialog = std::move(fn);
		}

		void SetZoomRequest(std::function<void(float)> fn)
		{
			m_OnZoomRequest = std::move(fn);
		}

		[[nodiscard]] float GetZoom() const { return m_EditorZoom; }
		void SetZoom(float zoom);
		void SetCodeRenderer(Renderer* r) { m_CodeRenderer = r; }

		void SetCtrlStateGetter(std::function<bool()> fn)
		{
			m_IsCtrlDown = std::move(fn);
		}

		void SaveActiveTab(bool saveAs = false)
		{
			if (Tab* t = activeTab())
				saveTab(*t, saveAs);
		}

		void SaveAllTabs()
		{
			for (auto& t : m_Tabs)
				if (t->dirty)
					saveTab(*t, false);
		}

		void SaveAllTabsSilently()
		{
			for (auto& t : m_Tabs)
				if (t->dirty && !t->path.empty())
					saveTab(*t, false);
		}

		[[nodiscard]] std::vector<std::string> GetOpenFiles() const;
		[[nodiscard]] std::string GetActiveFilePath() const;

		[[nodiscard]] std::vector<EditorFileState> CaptureFileStates() const;
		void ApplyFileStates(const std::vector<EditorFileState>& states);

		void switchTabTo(int idx);

		void rebuildFolds(Tab& t);

		void SetOnTabListChanged(std::function<void()> fn)
		{
			m_OnTabListChanged = std::move(fn);
		}

		void SetOnFileSaved(std::function<void(const std::string&)> fn)
		{
			m_OnFileSaved = std::move(fn);
		}

		void doUndo(Tab& t);
		void doRedo(Tab& t);
		void doCopy(Tab& t);
		void doCut(Tab& t);
		void doPaste(Tab& t);

		void SetDpiScale(float scale);

		void ToggleBreakpoint(const std::string& file, int line);
		[[nodiscard]] const std::set<int>* GetBreakpoints(const std::string& file) const;
		void SetExecutionLine(const std::string& fullname, int line);
		void ClearExecutionLine();

		void GotoLocation(const std::string& file, int line, int column = 1);

		void SetDiagnostics(const std::vector<Diagnostic>& diags);
		void ClearDiagnostics();
		[[nodiscard]] int DiagnosticCountFor(const std::string& path, bool errorsOnly) const;
	private:
		std::function<std::string()>			m_GetClipboard;
		std::function<void(const std::string&)>	m_SetClipboard;

		Renderer*	m_Renderer = nullptr;
		Renderer*	m_CodeRenderer = nullptr;
		[[nodiscard]] Renderer* codeRenderer() const { return m_CodeRenderer ? m_CodeRenderer : m_Renderer; }
		EditorTheme	m_Theme;

		void UpdateTheme();
		Theme m_LastAppliedTheme = Theme::Dark;

		float m_CloseButtonXOffset = 20.0f;
		float m_DpiScale = 1.0f;

		std::vector<std::unique_ptr<Tab>> m_Tabs;
		std::map<std::string, std::set<int>> m_Breakpoints;

		struct LineDiag
		{
			int		line = 1;
			int		column = 1;
			bool	isError = true;
		};

		std::map<std::string, std::vector<LineDiag>> m_Diags;
		std::map<std::string, std::pair<int, int>> m_DiagCounts;
		mutable std::map<std::string, std::string> m_NormPathCache;
		const std::string& cachedNormPath(const std::string& raw) const;
		void drawDiagnosticUnderlines(Tab& t, float textX, float textY, float textH, const std::string& normPath);
		std::string	m_ExecFullname;
		int			m_ExecLine = 0;
		int m_Active = -1;

		float m_vpX = 0, m_vpY = 0, m_vpW = 0, m_vpH = 0;

		float m_TabBarH = 32.0f;
		float m_LineHeight = 20.0f;
		float m_GutterWidth = 60.0f;
		int   m_GutterDigits = -1;
		void  updateGutterWidth(int lines);
		float m_ScrollBarSize = 14.0f;
		float m_CharScale = 1.0f;
		double m_CurrentTime = 0.0;

		float m_MouseX = -1.0f;
		float m_MouseY = -1.0f;

		double		m_LastClickTime = 0.0;
		Position	m_LastClickPos;
		int			m_ClickCount = 0;

		bool m_CursorVisible = true;
		bool m_Dragging = false;

		struct CompletionState
		{
			bool active = false;
			std::vector<CompletionItem> items;
			int		selected = 0;
			float	popupX = 0;
			float	popupY = 0;
			int		replaceStart = 0;
			int		replaceEnd = 0;
		};

		CompletionEngine m_Completion;
		CompletionState  m_Comp;

		NavigationHistory m_Nav;
		void goToDefinition();
		void jumpTo(Tab* target, int line, int col);
		bool gotoFileLocation(const std::string& path, int line, int col);
		void navBack();
		void navForward();
		NavLocation captureNavLocation();
		void jumpToMatchingBrace(Tab& t, bool forward);

		struct RefHighlight
		{
			bool active = false;
			std::vector<std::pair<int, std::pair<int, int>>> occurrences;
		};
		RefHighlight	m_RefHighlight;
		Position		m_LastRefScanPos;
		uint64_t		m_LastRefRev = 0;
		const TextBuffer* m_LastRefBuf = nullptr;
		std::u32string	m_LastRefWord;

		std::function<std::string()> m_SaveAsDialog;

		std::function<bool()> m_IsCtrlDown;
		std::function<void(float)> m_OnZoomRequest;
		float m_EditorZoom = 1.0f;
		void applyMetrics();

		ProjectIndex* m_ProjectIndex = nullptr;
		Tab* FindTabByPath(const std::string& path);

		bool saveTab(Tab& t, bool saveAs);

		void updateReferenceHighlights(Tab& t);
		void drawReferenceHighlights(Tab& t, float textX, float textY, float textW, float textH);

		void triggerCompletion(bool force);
		bool tryMemberCompletion(Tab& t, Position cur);
		void appendProjectSymbols(Tab& t, const std::u32string& prefix, std::vector<CompletionItem>& items);
		std::u32string wordPrefixAt(const Tab& t, Position cur) const;
		bool atMemberContext(const Tab& t, Position cur) const;
		void placeCompletionPopup(Tab& t, int replaceStart);
		void cancelCompletion();
		void moveCompletion(int dir);
		void acceptCompletion();
		void drawCompletionPopup(Tab& t, float textX, float textY, float textH);

		bool onKeyPressed(KeyPressedEvent& e);
		bool onChar(CharEvent& e);
		bool onMouseButtonPressed(MouseButtonPressedEvent& e);
		bool onMouseButtonReleased(MouseButtonReleasedEvent& e);
		bool onMouseMoved(MouseMovedEvent& e);
		bool onMouseScrolled(MouseScrolledEvent& e);

		void layout(float x, float y, float w, float h);
		void syncBars(Tab& t);
		void refreshLongestWidth(Tab& t);
		void applyScrollFromBars(Tab& t);
		void ensureCursorVisible(Tab& t);

		void applyEdit(Tab& t, Position from, Position to, std::u32string_view text) const;
		void insertText(Tab& t, std::u32string_view text);
		void deleteSelection(Tab& t);
		void backspace(Tab& t);
		void deleteForward(Tab& t);
		void newline(Tab& t);
		void tabKey(Tab& t, bool shift);
		void indentLines(Tab& t, int lineFrom, int lineTo, int delta);
		void moveCursor(Tab& t, Position p, bool selecting);
		void moveLeft(Tab& t, bool selecting, bool byWord);
		void moveRight(Tab& t, bool selecting, bool byWord);
		void moveUp(Tab& t, bool selecting);
		void moveDown(Tab& t, bool selecting);
		void moveHome(Tab& t, bool selecting, bool docStart);
		void moveEnd(Tab& t, bool selecting, bool docEnd);
		void movePageUp(Tab& t, bool selecting);
		void movePageDown(Tab& t, bool selecting);
		void toggleComment(Tab& t);

		[[nodiscard]] Position	pixelToPosition(Tab& t, float x, float y) const;
		[[nodiscard]] float		colToX(const Tab& t, int line, int col) const;

		struct WidthCacheEntry
		{
			uint64_t			serial = 0;
			int					line = -1;
			int					length = -1;
			float				scale = 0.0f;
			uint64_t			revision = 0;
			std::vector<float>	prefix;
		};

		mutable std::unordered_map<uint64_t, WidthCacheEntry> m_WidthCache;

		[[nodiscard]] int		xToCol(const Tab& t, int line, float x) const;

		void drawTabBar();
		void drawGutter(Tab& t, float textTop, float textH);
		void drawTextLines(Tab& t, float textX, float textY, float textW, float textH);
		void drawSelection(Tab& t, float textX, float textY, float textW, float textH);
		void drawCurrentLine(Tab& t, float textX, float textY, float textW);
		void drawCursor(Tab& t, float textX, float textY, float textH);
		void drawScrollBars(Tab& t);

		struct SearchMatch
		{
			int line = 0;
			int col = 0;
			int len = 0;
		};

		struct SearchState
		{
			bool active = false;
			bool replaceMode = false;
			int  focusedField = 0;             // 0 = query, 1 = replace

			std::u32string query;
			std::u32string replaceText;
			int queryCursor = 0;
			int replaceCursor = 0;

			bool caseSensitive = false;
			bool wholeWord = false;
			bool usePattern = false;

			std::vector<SearchMatch> matches;
			int  currentMatch = -1;

			bool	pending = false;
			double	pendingAt = 0.0;

			float panelX = 0, panelY = 0, panelW = 0, panelH = 0;
			float queryBoxX = 0, queryBoxY = 0, queryBoxW = 0, queryBoxH = 0;
			float replaceBoxX = 0, replaceBoxY = 0, replaceBoxW = 0, replaceBoxH = 0;
			float closeBtnX = 0, closeBtnY = 0, closeBtnSize = 0;
			float nextBtnX = 0, prevBtnX = 0, caseBtnX = 0;
			float wordBtnX = 0, patternBtnX = 0;
			float replaceBtnX = 0, replaceAllBtnX = 0;
			float btnY = 0, btnSize = 0;
		};

		SearchState m_Search;

		void openSearch(bool replaceMode);
		void closeSearch();
		void performSearch(Tab& t);
		void gotoMatch(Tab& t, int idx);
		void gotoNextMatch(Tab& t);
		void gotoPrevMatch(Tab& t);
		void replaceCurrentMatch(Tab& t);
		void replaceAllMatches(Tab& t);
		bool handleSearchClick(float x, float y);

		void searchInputChar(char32_t c);
		void searchInputBackspace();
		void searchInputDelete();
		void searchInputMoveLeft();
		void searchInputMoveRight();

		void drawSearchPanel(Tab& t);
		void drawSearchHighlights(Tab& t, float textX, float textY, float textW, float textH);
		void drawSearchBtn(float x, float y, float w, float h, std::u32string_view label, bool active);

		void selectWordAt(Tab& t, Position p);
		void selectLineAt(Tab& t, Position p);
		void selectNextOccurrence(Tab& t);
		[[nodiscard]] Position findNextOccurrence(Tab& t, std::u32string_view word, Position after) const;

		enum class InputPopupMode : uint8_t { None, GoToLine, GoToSymbol, Rename };

		struct SymbolCopy
		{
			std::u32string	name;
			std::u32string	typeName;
			SymbolKind		kind = SymbolKind::Unknown;
			int				line = 0;
			int				col = 0;
		};

		struct InputPopup
		{
			InputPopupMode mode = InputPopupMode::None;
			std::u32string text;
			int caret = 0;
			int selected = 0;
			std::vector<SymbolCopy> matches;
			float x = 0, y = 0, w = 0, h = 0;
		};

		InputPopup m_InputPopup;

		void openInputPopup(InputPopupMode mode);
		void closeInputPopup();
		void refreshInputPopupMatches();
		void acceptInputPopup();
		void drawInputPopup();

		struct RefPanelItem
		{
			std::string		path;
			int line = 0;
			int colStart = 0;
			int colEnd = 0;
			std::u32string preview;
		};

		struct RefPanel
		{
			bool active = false;
			std::u32string word;
			std::vector<RefPanelItem> items;
			int selected = 0;
			float h = 180.0f;
		};

		RefPanel m_RefPanel;

		void openRefPanel();
		void drawRefPanel();
		void jumpToRefItem(int idx);
		void performRename(std::u32string_view newName);

		struct FoldRegion
		{
			int  startLine = 0;
			int  endLine = 0;
			bool collapsed = false;
		};

		std::vector<FoldRegion> m_Folds;
		mutable std::vector<std::pair<int, int>> m_HiddenScratch;

		mutable std::vector<int>	m_RowToLine;
		mutable std::vector<int>	m_LineToRow;
		mutable uint64_t			m_FoldMapSignature = 0;
		mutable bool				m_FoldMapValid = false;

		mutable std::vector<std::u32string>	m_GutterLineText;
		mutable std::vector<float>			m_GutterLineWidth;
		mutable float						m_GutterLineScale = -1.0f;

		void ensureFoldMap(const Tab& t) const;

		void toggleFoldAt(Tab& t, int line);
		void collectHiddenRanges(const Tab& t, std::vector<std::pair<int, int>>& out) const;
		[[nodiscard]] bool	isLineHidden(const Tab& t, int line) const;
		[[nodiscard]] int	lineToVisualRow(const Tab& t, int line) const;
		[[nodiscard]] int	visualRowToLine(const Tab& t, int row) const;
		[[nodiscard]] int	visualRowCount(const Tab& t) const;

		void jumpToPosition(Tab& t, Position target, bool recordHistory);

		std::function<void()> m_OnTabListChanged;
		std::function<void(const std::string&)> m_OnFileSaved;
	};

}
