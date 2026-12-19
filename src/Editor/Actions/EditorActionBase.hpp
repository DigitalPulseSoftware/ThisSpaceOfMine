// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_EDITOR_ACTIONS_EDITORACTIONBASE_HPP
#define TSOM_EDITOR_ACTIONS_EDITORACTIONBASE_HPP

#include <NazaraUtils/Prerequisites.hpp>
#include <string>

namespace tsom
{
	class SystemEditionState;

	class EditorActionBase
	{
		public:
			inline EditorActionBase(std::string_view id, Nz::UInt32 actionIndex, std::string_view name);
			EditorActionBase(const EditorActionBase&) = delete;
			EditorActionBase(EditorActionBase&&) = default;
			virtual ~EditorActionBase();

			virtual void Apply(SystemEditionState& systemEdition) = 0;

			inline Nz::UInt32 GetActionIndex() const;
			inline std::string_view GetId() const;
			inline std::string_view GetName() const;

			inline bool Merge(const EditorActionBase& other);

			virtual void Revert(SystemEditionState& systemEdition) = 0;

			EditorActionBase& operator=(const EditorActionBase&) = delete;
			EditorActionBase& operator=(EditorActionBase&&) = delete;

		private:
			virtual bool MergeImpl(const EditorActionBase& other);

			std::string_view m_id;
			std::string_view m_name;
			Nz::UInt32 m_actionIndex;
	};
}

#include <Editor/Actions/EditorActionBase.inl>

#endif // TSOM_EDITOR_ACTIONS_EDITORACTIONBASE_HPP
