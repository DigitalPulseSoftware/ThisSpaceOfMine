// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

namespace tsom
{
	template<typename F>
	void tsom::GpuTransferAppComponent::RecordAsyncCommands(F&& callback)
	{
		std::unique_lock lock(m_mutex);
		if (m_isMultithreadingAllowed)
			callback(GetThreadAsyncCommands());
		else
			m_sequentialTransfers.emplace_back(std::move(callback));
	}
}
