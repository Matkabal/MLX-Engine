#include "editor/ConsolePanel.h"

#include "core/Logger.h"

#if DX11_WITH_IMGUI
#include "imgui.h"
#endif

#include <string>
#include <vector>

namespace editor
{
    void ConsolePanel::Draw()
    {
#if DX11_WITH_IMGUI
        if (!ImGui::Begin("Console"))
        {
            ImGui::End();
            return;
        }

        // Filter combo.
        const char* filterItems[] = {"All", "Debug", "Info", "Warn", "Error"};
        static int filterIndex = 0;
        ImGui::Combo("Level", &filterIndex, filterItems, IM_ARRAYSIZE(filterItems));

        // Search box.
        static char searchBuffer[256] = {};
        ImGui::InputText("Search", searchBuffer, sizeof(searchBuffer));

        // Clear button.
        if (ImGui::Button("Clear"))
        {
            core::Logger::Instance().Clear();
        }

        ImGui::Separator();

        // Drain the log ring on the main thread.
        std::vector<core::Logger::LogEntry> entries;
        core::Logger::Instance().GetLogRingSnapshot(entries);

        // Filter and search.
        for (const auto& entry : entries)
        {
            if (filterIndex > 0 && static_cast<int>(entry.level) != filterIndex - 1)
            {
                continue;
            }

            if (searchBuffer[0] != '\0')
            {
                if (entry.message.find(searchBuffer) == std::string::npos)
                {
                    continue;
                }
            }

            // Color by level.
            ImVec4 color(1.0f, 1.0f, 1.0f, 1.0f);
            switch (entry.level)
            {
            case core::LogLevel::Debug:
                color = ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
                break;
            case core::LogLevel::Info:
                color = ImVec4(0.6f, 0.9f, 0.6f, 1.0f);
                break;
            case core::LogLevel::Warn:
                color = ImVec4(1.0f, 0.8f, 0.3f, 1.0f);
                break;
            case core::LogLevel::Error:
                color = ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
                break;
            }

            ImGui::TextColored(color, "%s", entry.message.c_str());
        }

        // Auto-scroll: scroll to bottom if content exceeds visible area.
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20.0f)
        {
            ImGui::SetScrollHereY(1.0f);
        }

        ImGui::End();
#endif
    }
}