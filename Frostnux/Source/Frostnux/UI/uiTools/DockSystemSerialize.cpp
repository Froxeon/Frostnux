#include <fxpch.h>
#include "Frostnux/UI/uiTools/TextRenderer.h"
#include "DockSystem.h"
#include "uiWindow.h"
#include "TextRenderer.h"
#include "MouseCircle.h"
#include "PopupMenu.h"
#include "DockSystemInternal.h"
#include "Frostnux/Core/Application.h"
#include "Frostnux/Renderer/Renderer2D.h"
#include "Frostnux/Events/MouseEvent.h"
#include "Frostnux/Events/KeyEvent.h"
#include "../CodeEditor/CodeEditor.h"
#include <GLFW/glfw3.h>
#include <cmath>

namespace Frostnux {

	using namespace dockdetail;

	nlohmann::json DockSystem::SerializeNode(const DockNode* node) const
	{
		nlohmann::json j;
		if (!node) return j;

		if (node->IsLeaf())
		{
			j["type"] = "leaf";
			if (node->reserved) j["reserved"] = true;
			else
			{
				nlohmann::json tabs = nlohmann::json::array();
				for (auto* w : node->tabs)
				{
					const std::string name = WindowName(w);
					if (!name.empty()) tabs.push_back(name);
				}
				j["tabs"] = tabs;
				j["activeTab"] = node->activeTab;
			}
			if (node->collapsed) j["collapsed"] = true;
			if (node->autoHidden) j["autoHidden"] = true;
		}
		else
		{
			j["type"] = "split";
			j["horizontal"] = node->horizontal;
			j["ratio"] = node->ratio;
			j["a"] = SerializeNode(node->a.get());
			j["b"] = SerializeNode(node->b.get());
		}
		return j;
	}

	void DockSystem::SaveLayout(const std::filesystem::path& path) const
	{
		if (!m_Root) return;

		nlohmann::json root;
		root["version"] = 4;
		root["root"] = SerializeNode(m_Root.get());

		nlohmann::json pinned = nlohmann::json::array();
		std::function<void(DockNode*)> rec = [&](DockNode* n)
			{
				if (!n) return;
				if (n->IsLeaf())
				{
					for (auto* w : n->tabs) if (w->m_IsPinned)
					{
						const std::string name = WindowName(w);
						if (!name.empty()) pinned.push_back(name);
					}
					return;
				}
				rec(n->a.get()); rec(n->b.get());
			};
		if (m_Root) rec(m_Root.get());
		root["pinned"] = pinned;

		if (m_MaximizedLeaf && !m_MaximizedLeaf->tabs.empty())
			root["maximized"] = WindowName(m_MaximizedLeaf->tabs[0]);
		else root["maximized"] = nullptr;

		if (m_FocusedWindow) root["focused"] = WindowName(m_FocusedWindow);
		else root["focused"] = nullptr;

		nlohmann::json floating = nlohmann::json::array();
		for (auto* w : m_FloatingWindows)
		{
			if (!w) continue;
			const std::string name = WindowName(w);
			if (name.empty()) continue;
			nlohmann::json f;
			f["name"] = name;
			f["x"] = w->m_RectX; f["y"] = w->m_RectY;
			f["w"] = w->m_RectWidth; f["h"] = w->m_RectHeight;
			floating.push_back(f);
		}
		root["floating"] = floating;

		std::error_code ec;
		std::filesystem::create_directories(path.parent_path(), ec);
		std::ofstream file(path);
		if (!file) return;
		file << root.dump(4);
	}

	std::unique_ptr<DockNode> DockSystem::DeserializeNode(const nlohmann::json& j)
	{
		if (!j.contains("type")) return nullptr;

		auto node = std::make_unique<DockNode>();
		const std::string type = j["type"].get<std::string>();

		if (type == "leaf")
		{
			node->type = DockNode::Type::Leaf;
			node->reserved = j.value("reserved", false);
			node->collapsed = j.value("collapsed", false);
			node->autoHidden = j.value("autoHidden", false);

			if (!node->reserved && j.contains("tabs"))
			{
				for (const auto& tabName : j["tabs"])
				{
					uiWindow* w = FindWindowByName(tabName.get<std::string>());
					if (w)
					{
						node->tabs.push_back(w);
						w->SetDocked(true);
						w->SetFloating(false);
					}
				}
				node->activeTab = std::clamp(j.value("activeTab", 0), 0, std::max(0, (int)node->tabs.size() - 1));
			}
		}
		else if (type == "split")
		{
			node->type = DockNode::Type::Split;
			node->horizontal = j.value("horizontal", true);
			node->ratio = std::clamp(j.value("ratio", 0.5f), 0.1f, 0.9f);

			if (j.contains("a")) node->a = DeserializeNode(j["a"]);
			if (j.contains("b")) node->b = DeserializeNode(j["b"]);

			if (!node->a && !node->b) return nullptr;
			if (!node->a) return std::move(node->b);
			if (!node->b) return std::move(node->a);
		}

		return node;
	}

	bool DockSystem::LoadLayout(const std::filesystem::path& path)
	{
		std::ifstream file(path);
		if (!file) return false;

		nlohmann::json j;
		try { file >> j; }
		catch (...) { return false; }

		if (!j.contains("root")) return false;

		auto newRoot = DeserializeNode(j["root"]);
		if (!newRoot) return false;

		m_Root = std::move(newRoot);
		m_LayoutPath = path;
		m_MaximizedLeaf = nullptr;
		m_FocusedWindow = nullptr;

		if (j.contains("pinned") && j["pinned"].is_array())
		{
			for (const auto& n : j["pinned"])
			{
				uiWindow* w = FindWindowByName(n.get<std::string>());
				if (w) w->m_IsPinned = true;
			}
			std::vector<DockNode*> leaves;
			CollectLeaves(m_Root.get(), leaves);
			for (auto* l : leaves) SortTabsByPinned(*l);
		}

		m_FloatingWindows.clear();
		if (j.contains("floating") && j["floating"].is_array())
		{
			for (const auto& f : j["floating"])
			{
				const std::string name = f.value("name", "");
				uiWindow* w = FindWindowByName(name);
				if (!w) continue;
				w->m_RectX = f.value("x", 100.0f * m_DpiScale);
				w->m_RectY = f.value("y", 100.0f * m_DpiScale);
				w->m_RectWidth = f.value("w", 400.0f * m_DpiScale);
				w->m_RectHeight = f.value("h", 300.0f * m_DpiScale);
				w->SetDocked(false);
				w->SetFloating(true);
				m_FloatingWindows.push_back(w);
			}
		}

		if (j.contains("maximized") && !j["maximized"].is_null())
		{
			const std::string mn = j["maximized"].get<std::string>();
			uiWindow* mw = FindWindowByName(mn);
			if (mw && mw->IsVisible())
			{
				DockNode* leaf = FindLeaf(mw);
				if (leaf) m_MaximizedLeaf = leaf;
			}
		}

		if (j.contains("focused") && !j["focused"].is_null())
		{
			const std::string fn = j["focused"].get<std::string>();
			uiWindow* fw = FindWindowByName(fn);
			if (fw) SetFocusedWindow(fw);
		}

		RebuildLayout(true);
		return true;
	}

}
