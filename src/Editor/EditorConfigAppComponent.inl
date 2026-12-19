// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

namespace tsom
{
	inline EditorConfigFile& EditorConfigAppComponent::GetConfig()
	{
		return m_configFile;
	}

	inline const EditorConfigFile& EditorConfigAppComponent::GetConfig() const
	{
		return m_configFile;
	}
}
