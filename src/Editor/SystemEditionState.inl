// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

namespace tsom
{
	template<typename T, typename ...Args>
	void SystemEditionState::PushAction(Args&&... args)
	{
		m_redoStack.clear();

		T action(std::forward<Args>(args)...);
		action.Apply(*this);

		if (!m_actionStack.empty())
		{
			if (m_actionStack.back()->GetId() == action.GetId() && m_actionStack.back()->Merge(action))
				return;
		}

		m_actionStack.push_back(std::make_unique<T>(std::move(action)));
	}
}
