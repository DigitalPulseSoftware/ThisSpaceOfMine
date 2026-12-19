// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <Editor/Actions/EditorActionBase.hpp>

namespace tsom
{
	EditorActionBase::~EditorActionBase() = default;

	bool EditorActionBase::MergeImpl(const EditorActionBase& other)
	{
		return false;
	}
}
