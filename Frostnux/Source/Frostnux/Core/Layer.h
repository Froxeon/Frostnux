#pragma once
#include "Frostnux/Events/Event.h"

namespace Frostnux {

	class Layer
	{
	public:
		Layer(const std::string& name = "Layer");
		virtual ~Layer() = default;

		virtual void OnAttach() {}
		virtual void OnDetach() {}
		virtual void OnUpdate(float deltaTime) {}
		virtual bool OnEvent(Event& event) { return false; }
		virtual bool RequestClose() { return false; }
		virtual bool WantsRedraw() const { return false; }

		inline const std::string& GetName() const { return m_DebugName; }
	protected:
		std::string m_DebugName;
	};

}
