// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_EDITOR_EDITORCONFIGAPPCOMPONENT_HPP
#define TSOM_EDITOR_EDITORCONFIGAPPCOMPONENT_HPP

#include <CommonLib/ConfigFile.hpp>
#include <Nazara/Core/ApplicationComponent.hpp>
#include <filesystem>

namespace tsom
{
	class EditorConfigFile : public ConfigFile
	{
		public:
			EditorConfigFile();

			static constexpr std::string_view FileName = "editorconfig.lua";

			static std::filesystem::path GetPath();
	};

	class EditorConfigAppComponent final : public Nz::ApplicationComponent
	{
		public:
			EditorConfigAppComponent(Nz::ApplicationBase& app);
			EditorConfigAppComponent(const EditorConfigAppComponent&) = delete;
			EditorConfigAppComponent(EditorConfigAppComponent&&) = delete;
			~EditorConfigAppComponent() = default;

			inline EditorConfigFile& GetConfig();
			inline const EditorConfigFile& GetConfig() const;

			void Save();

			EditorConfigAppComponent& operator=(const EditorConfigAppComponent&) = delete;
			EditorConfigAppComponent& operator=(EditorConfigAppComponent&&) = delete;

		private:
			EditorConfigFile m_configFile;
	};
}

#include <Editor/EditorConfigAppComponent.inl>

#endif // TSOM_EDITOR_EDITORCONFIGAPPCOMPONENT_HPP
