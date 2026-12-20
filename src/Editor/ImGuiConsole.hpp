// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#pragma once

#ifndef TSOM_EDITOR_IMGUICONSOLE_HPP
#define TSOM_EDITOR_IMGUICONSOLE_HPP

#include <NazaraUtils/Prerequisites.hpp>
#include <spdlog/sinks/base_sink.h>
#include <mutex>
#include <string>
#include <vector>

namespace tsom
{
	class ImGuiConsole final : public spdlog::sinks::base_sink<spdlog::details::null_mutex>
	{
		public:
			inline ImGuiConsole();
			ImGuiConsole(const ImGuiConsole&) = delete;
			ImGuiConsole(ImGuiConsole&&) = delete;
			~ImGuiConsole() = default;

			void ClearLogs();

			void Draw();

			ImGuiConsole& operator=(const ImGuiConsole&) = delete;
			ImGuiConsole& operator=(ImGuiConsole&&) = delete;

		private:
			void flush_() override;
			void sink_it_(const spdlog::details::log_msg& msg) override;

			struct LogEntry
			{
				spdlog::level::level_enum level;
				std::string log;
			};

			std::mutex m_logMutex;
			std::vector<LogEntry> m_logs;
			bool m_autoScroll;
	};
}

#include <Editor/ImGuiConsole.inl>

#endif // TSOM_EDITOR_IMGUICONSOLE_HPP
