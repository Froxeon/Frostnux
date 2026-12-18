#pragma once
#include "Frostnux/ProjectService/TextBuffer.h"
#include "Highlighter.h"
#include "Frostnux/ProjectService/SymbolIndex.h"
#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>

namespace Frostnux::Language { class IFrontend; }

namespace Frostnux {

	inline uint64_t NextTabSerial()
	{
		static std::atomic<uint64_t> s_Serial{ 1 };
		return s_Serial.fetch_add(1, std::memory_order_relaxed);
	}

	class Selection
	{
	public:
		void set(Position anchor, Position active) { anchor_ = anchor; active_ = active; }
		void clear(Position p) { anchor_ = active_ = p; }

		[[nodiscard]] bool		empty()		const { return anchor_ == active_; }
		[[nodiscard]] Position	start()		const { return std::min(anchor_, active_); }
		[[nodiscard]] Position	end()		const { return std::max(anchor_, active_); }
		[[nodiscard]] Position	anchor()	const { return anchor_; }
		[[nodiscard]] Position	active()	const { return active_; }

		void setActive(Position p) { active_ = p; }
		void setAnchor(Position p) { anchor_ = p; }
	private:
		Position anchor_, active_;
	};

	struct Edit
	{
		Position		from;
		Position		to;
		std::u32string	removed;
		std::u32string	inserted;
	};

	class UndoStack
	{
	public:
		void push(Edit e)
		{
			undo_.push_back(std::move(e));
			while (undo_.size() > kMaxEntries) undo_.pop_front();
			redo_.clear();
		}
		[[nodiscard]] bool canUndo() const { return !undo_.empty(); }
		[[nodiscard]] bool canRedo() const { return !redo_.empty(); }

		Edit popUndo()
		{
			Edit e = std::move(undo_.back()); undo_.pop_back();
			redo_.push_back(e);
			return e;
		}
		Edit popRedo()
		{
			Edit e = std::move(redo_.back()); redo_.pop_back();
			undo_.push_back(e);
			return e;
		}
		void clear() { undo_.clear(); redo_.clear(); }
	private:
		static constexpr size_t kMaxEntries = 1000;
		std::deque<Edit> undo_, redo_;
	};

	class ScrollBar
	{
	public:
		enum class Orientation : uint8_t { Vertical, Horizontal };

		explicit ScrollBar(Orientation o = Orientation::Vertical) : m_orient(o) {}

		void setContent(double content, double viewport)
		{
			m_content = content;
			m_viewport = viewport;
			m_value = std::clamp(m_value, 0.0, maxScroll());
			updateThumb();
		}
		void setValue(double v)
		{
			m_value = std::clamp(v, 0.0, maxScroll());
			updateThumb();
		}
		[[nodiscard]] double value()		const { return m_value; }
		[[nodiscard]] double maxScroll()	const { return std::max(0.0, m_content - m_viewport); }

		void layout(double x, double y, double w, double h)
		{
			m_trackX = x; m_trackY = y; m_trackW = w; m_trackH = h;
			updateThumb();
		}

		[[nodiscard]] bool hitTest(double x, double y) const
		{
			return x >= m_trackX && x <= m_trackX + m_trackW && y >= m_trackY && y <= m_trackY + m_trackH;
		}

		bool onMouseDown(double x, double y)
		{
			if (!hitTest(x, y)) return false;
			double p = (m_orient == Orientation::Vertical) ? (y - m_trackY) : (x - m_trackX);
			if (p >= m_thumbPos && p <= m_thumbPos + m_thumbLen)
			{
				m_dragging = true;
				m_dragOffset = p - m_thumbPos;
			}
			else
			{
				double page = m_viewport * (p < m_thumbPos ? -1 : 1);
				setValue(m_value + page);
				m_dragging = true;
				m_dragOffset = m_thumbLen / 2;
			}
			return true;
		}

		bool onMouseMove(double x, double y)
		{
			if (!m_dragging) return false;
			double trackLen = (m_orient == Orientation::Vertical) ? m_trackH : m_trackW;
			double range = trackLen - m_thumbLen;
			if (range <= 0) return true;
			double p = (m_orient == Orientation::Vertical) ? (y - m_trackY) : (x - m_trackX);
			double t = std::clamp((p - m_dragOffset) / range, 0.0, 1.0);
			m_value = t * maxScroll();
			updateThumb();
			return true;
		}

		void onMouseUp() { m_dragging = false; }

		[[nodiscard]] bool isDragging() const { return m_dragging; }

		[[nodiscard]] double trackX()	const { return m_trackX; }
		[[nodiscard]] double trackY()	const { return m_trackY; }
		[[nodiscard]] double trackW()	const { return m_trackW; }
		[[nodiscard]] double trackH()	const { return m_trackH; }
		[[nodiscard]] double thumbPos()	const { return m_thumbPos; }
		[[nodiscard]] double thumbLen()	const { return m_thumbLen; }
	private:
		void updateThumb()
		{
			double trackLen = (m_orient == Orientation::Vertical) ? m_trackH : m_trackW;
			if (m_content <= m_viewport || m_content <= 0)
			{
				m_thumbLen = trackLen; m_thumbPos = 0; return;
			}
			m_thumbLen = std::max(24.0, trackLen * m_viewport / m_content);
			double range = trackLen - m_thumbLen;
			double t = (maxScroll() > 0) ? m_value / maxScroll() : 0;
			m_thumbPos = t * range;
		}

		double m_content = 0, m_viewport = 0, m_value = 0;
		double m_trackX = 0, m_trackY = 0, m_trackW = 0, m_trackH = 0;
		double m_thumbPos = 0, m_thumbLen = 0;
		double m_dragOffset = 0;
		Orientation m_orient;
		bool   m_dragging = false;
	};

	struct SymbolBuild
	{
		std::atomic<bool>	ready{ false };
		SymbolIndex			index;
	};

	struct Tab
	{
		uint64_t		serial = NextTabSerial();

		std::u32string	title = U"untitled";
		std::string		path;

		TextBuffer	buffer;
		UndoStack	undo;
		Highlighter	highlighter;
		SymbolIndex	symbols;

		Language::LangId	language = Language::LangId::Cpp;
		std::shared_ptr<SymbolBuild>	symbolBuild;
		bool	symbolBuildRunning = false;
		uint64_t	symbolRevision = 0;
		uint64_t	buildRevision = 0;

		Selection	selection;
		ScrollBar	vbar{ ScrollBar::Orientation::Vertical };
		ScrollBar	hbar{ ScrollBar::Orientation::Horizontal };

		double scrollX = 0;
		double scrollY = 0;
		double longestWidth = 0;
		double symbolsDirtyAt = 0.0;

		int desiredCol = 0;

		bool dirty = false;
		bool longestDirty = true;

		std::vector<float>		lineWidths;
		std::vector<uint8_t>	lineWidthDirty;
		bool symbolsDirty = false;
		bool bom = false;
		bool crlf = false;
		bool bytePreserved = false;

		void invalidateHighlight();
		void markSymbolsDirty(double now);
		void RefreshLanguage();

		[[nodiscard]] Language::IFrontend* frontend() const;
	};

}
