// Copyright (C) 2026 Jérôme "SirLynix" Leclercq (lynix680@gmail.com)
// This file is part of the "This Space Of Mine" project
// For conditions of distribution and use, see copyright notice in LICENSE

#include <Editor/ImGuiConsole.hpp>
#include <NazaraUtils/Algorithm.hpp>
#include <imgui.h>

namespace tsom
{
	void ImGuiConsole::ClearLogs()
	{
		m_logs.clear();
	}

	void ImGuiConsole::Draw()
	{
		if (!ImGui::Begin("Console"))
		{
			ImGui::End();
			return;
		}

		if (ImGui::SmallButton("Clear"))
			ClearLogs();

		ImGui::SameLine();

		bool copyToClipboard = ImGui::SmallButton("Copy");

		ImGui::Separator();

		if (ImGui::BeginPopup("Options"))
		{
			ImGui::Checkbox("Auto-scroll", &m_autoScroll);
			ImGui::EndPopup();
		}

		ImGui::SetNextItemShortcut(ImGuiMod_Ctrl | ImGuiKey_O, ImGuiInputFlags_Tooltip);
		if (ImGui::Button("Options"))
			ImGui::OpenPopup("Options");
		ImGui::SameLine();

		ImGuiStyle& style = ImGui::GetStyle();

		float footerHeightToReserve = /*style.SeparatorSize*/ + style.ItemSpacing.y + ImGui::GetFrameHeightWithSpacing();
		if (ImGui::BeginChild("Logs", ImVec2(0, -footerHeightToReserve), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_HorizontalScrollbar))
		{
			if (ImGui::BeginPopupContextWindow())
			{
				if (ImGui::Selectable("Clear"))
					ClearLogs();

				ImGui::EndPopup();
			}

			if (copyToClipboard)
				ImGui::LogToClipboard();

			std::unique_lock lock(m_logMutex);

			ImGuiListClipper clipper;
			clipper.Begin(Nz::SafeCaster(m_logs.size()));
			while (clipper.Step())
			{
				for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
				{
					auto& logEntry = m_logs[i];

					bool hasColor = true;
					switch (logEntry.level)
					{
						case spdlog::level::critical: ImGui::PushStyleColor(ImGuiCol_Text, ImColor(1.0f, 0.0f, 0.0f, 1.0f).Value); break;
						case spdlog::level::debug: ImGui::PushStyleColor(ImGuiCol_Text, ImColor(0.0f, 0.7f, 0.0f, 1.0f).Value); break;
						case spdlog::level::err: ImGui::PushStyleColor(ImGuiCol_Text, ImColor(0.7f, 0.0f, 0.0f, 1.0f).Value); break;
						case spdlog::level::warn: ImGui::PushStyleColor(ImGuiCol_Text, ImColor(0.7f, 0.7f, 0.0f, 1.0f).Value); break;

						default:
							hasColor = false;
					}

					ImGui::TextUnformatted(logEntry.log.data(), logEntry.log.data() + logEntry.log.size());

					if (hasColor)
						ImGui::PopStyleColor();
				}
			}

			if (copyToClipboard)
				ImGui::LogFinish();

			if (m_autoScroll && ImGui::GetScrollY() < ImGui::GetScrollMaxY())
				ImGui::SetScrollHereY(1.0f);
		}
		ImGui::EndChild();

		ImGui::End();
	}

	void ImGuiConsole::flush_()
	{
		/* nothing to do */
	}

	void ImGuiConsole::sink_it_(const spdlog::details::log_msg& msg)
	{
		spdlog::memory_buf_t outputBuffer;
		base_sink::formatter_->format(msg, outputBuffer);

		std::unique_lock lock(m_logMutex);
		auto& logEntry = m_logs.emplace_back();
		logEntry.level = msg.level;
		logEntry.log.assign(outputBuffer.data(), outputBuffer.size());
	}
}
