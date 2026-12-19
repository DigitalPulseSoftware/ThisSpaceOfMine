// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

namespace tsom
{
	inline EditorActionBase::EditorActionBase(std::string_view id, Nz::UInt32 actionIndex, std::string_view name) :
	m_id(id),
	m_name(name),
	m_actionIndex(actionIndex)
	{
	}

	inline Nz::UInt32 EditorActionBase::GetActionIndex() const
	{
		return m_actionIndex;
	}

	inline std::string_view EditorActionBase::GetId() const
	{
		return m_id;
	}

	inline std::string_view EditorActionBase::GetName() const
	{
		return m_name;
	}

	inline bool EditorActionBase::Merge(const EditorActionBase& other)
	{
		if (m_actionIndex != other.m_actionIndex || m_id != other.m_id)
			return false;

		return MergeImpl(other);
	}
}
