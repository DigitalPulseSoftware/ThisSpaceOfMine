// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_EDITOR_ACTIONS_PLANETACTIONS_HPP
#define TSOM_EDITOR_ACTIONS_PLANETACTIONS_HPP

#include <CommonLib/EntityProperties.hpp>
#include <Editor/FullPlanetDatabase.hpp>
#include <Editor/Actions/EditorActionBase.hpp>
#include <Nazara/Core/Uuid.hpp>
#include <Nazara/Math/Vector3.hpp>
#include <NazaraUtils/Prerequisites.hpp>
#include <entt/entt.hpp>
#include <nlohmann/json.hpp>

namespace tsom
{
	class AddPlanetAction : public EditorActionBase
	{
		public:
			AddPlanetAction(Nz::UInt32 actionIndex);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			Nz::Vector3d m_planetPosition;
			Nz::Uuid m_planetUuid;
			Nz::UInt32 m_planetSeed;
	};

	class RemovePlanetAction : public EditorActionBase
	{
		public:
			RemovePlanetAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			Nz::Uuid m_planetUuid;
			FullPlanetDatabase m_removedPlanet;
	};

	class UpdatePlanetAction : public EditorActionBase
	{
		public:
			UpdatePlanetAction(std::string_view id, Nz::UInt32 actionIndex, std::string_view name, Nz::Uuid planetUuid);

		protected:
			bool MergeImpl(const EditorActionBase& other) override;

			Nz::Uuid m_planetUuid;
	};


	class MovePlanetAction final : public UpdatePlanetAction
	{
		public:
			MovePlanetAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, const Nz::Vector3d& translation);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			bool MergeImpl(const EditorActionBase& other) override;

			Nz::Vector3d m_translation;
	};

	class UpdatePlanetChunkCountAction final : public UpdatePlanetAction
	{
		public:
			UpdatePlanetChunkCountAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, const Nz::Vector3ui32& chunkCount);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			bool MergeImpl(const EditorActionBase& other) override;

			Nz::Vector3ui32 m_oldChunkCount;
			Nz::Vector3ui32 m_newChunkCount;
	};

	class UpdatePlanetNameAction final : public UpdatePlanetAction
	{
		public:
			UpdatePlanetNameAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::string newName);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			bool MergeImpl(const EditorActionBase& other) override;

			std::string m_oldName;
			std::string m_newName;
	};

	class UpdatePlanetPropertyAction final : public UpdatePlanetAction
	{
		public:
			UpdatePlanetPropertyAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::string propertyName, EntityProperty propertyValue);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			bool MergeImpl(const EditorActionBase& other) override;

			std::string m_propertyName;
			nlohmann::json m_oldValue;
			EntityProperty m_newValue;
	};
}

#include <Editor/Actions/GeneratorActions.inl>

#endif // TSOM_EDITOR_ACTIONS_PLANETACTIONS_HPP
