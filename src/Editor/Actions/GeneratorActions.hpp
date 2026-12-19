// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_EDITOR_ACTIONS_GENERATORACTIONS_HPP
#define TSOM_EDITOR_ACTIONS_GENERATORACTIONS_HPP

#include <CommonLib/EntityProperties.hpp>
#include <Editor/Actions/EditorActionBase.hpp>
#include <ServerLib/Database/Schema.hpp>
#include <Nazara/Math/Vector3.hpp>
#include <NazaraUtils/Prerequisites.hpp>
#include <entt/entt.hpp>
#include <nlohmann/json.hpp>

namespace tsom
{
	class AddGeneratorAction final : public EditorActionBase
	{
		public:
			AddGeneratorAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			std::size_t m_createdGeneratorIndex;
			Nz::Uuid m_planetUuid;
	};

	class RemoveGeneratorAction final : public EditorActionBase
	{
		public:
			RemoveGeneratorAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::size_t generatorIndex);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			Database::PlanetGenerator m_removedGenerator;
			std::size_t m_generatorIndex;
			Nz::Uuid m_planetUuid;
	};

	class SwapGeneratorAction final : public EditorActionBase
	{
		public:
			SwapGeneratorAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::size_t generatorIndex1, std::size_t generatorIndex2);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			std::size_t m_generatorIndex1;
			std::size_t m_generatorIndex2;
			Nz::Uuid m_planetUuid;
	};

	class UpdateGeneratorAction : public EditorActionBase
	{
		public:
			UpdateGeneratorAction(std::string_view id, Nz::UInt32 actionIndex, std::string_view name, Nz::Uuid planetUuid, std::size_t generatorIndex);

		protected:
			bool MergeImpl(const EditorActionBase& other) override;

			std::size_t m_generatorIndex;
			Nz::Uuid m_planetUuid;
	};

	class UpdateGeneratorLabelAction final : public UpdateGeneratorAction
	{
		public:
			UpdateGeneratorLabelAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::size_t generatorIndex, std::string label);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			bool MergeImpl(const EditorActionBase& other) override;

			std::string m_label;
			std::string m_previousLabel;
	};

	class UpdateGeneratorPropertyAction final : public UpdateGeneratorAction
	{
		public:
			UpdateGeneratorPropertyAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::size_t generatorIndex, std::string propertyName, EntityProperty propertyValue);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			bool MergeImpl(const EditorActionBase& other) override;

			std::string m_propertyName;
			nlohmann::json m_oldValue;
			EntityProperty m_newValue;
	};

	class UpdateGeneratorScriptAction final : public UpdateGeneratorAction
	{
		public:
			UpdateGeneratorScriptAction(Nz::UInt32 actionIndex, Nz::Uuid planetUuid, std::size_t generatorIndex, std::string script);

			void Apply(SystemEditionState& systemEdition) override;

			void Revert(SystemEditionState& systemEdition) override;

		private:
			bool MergeImpl(const EditorActionBase& other) override;

			std::string m_script;
			std::string m_previousScript;
	};
}

#include <Editor/Actions/GeneratorActions.inl>

#endif // TSOM_EDITOR_ACTIONS_GENERATORACTIONS_HPP
