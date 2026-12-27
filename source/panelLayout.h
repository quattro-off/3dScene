#pragma once

// Общие приёмы раскладки панелей редактора (спецификация GUI v1.0 § 3):
// перенос строк и элементов при сужении панели, переносимый текст,
// минимальная ширина панели. Dear ImGui; зависимости — imgui.h.

#include "imgui.h"

#include <algorithm>

namespace app::layout
{
    // Минимальная ширина панели параметров, px при масштабе 1: в ней помещаются
    // строка кнопок секции «Скелет», две колонки флажков и поля секции «Управление».
    constexpr float kPanelMinWidth = 480.0f;

    // Переносимый текст цвета «выключенный» (подсказки, строки статуса).
    inline void TextWrappedDisabled(const char* text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", text);
        ImGui::PopStyleColor();
    }

    // Ширина элемента с подписью (кнопка, переключатель).
    inline float ItemWidth(const char* label)
    {
        const ImVec2 padding = ImGui::GetStyle().FramePadding;
        return ImGui::CalcTextSize(label).x + 2.0f * padding.x;
    }

    // Ставит следующий элемент (с подписью label) в ту же строку, если он
    // помещается до правого края окна; иначе элемент начинается с новой строки.
    inline void SameLineIfFits(const char* label, float gap = 0.0f)
    {
        const float nextRight = ImGui::GetCursorScreenPos().x + gap + ItemWidth(label);
        if (nextRight <= ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x)
            ImGui::SameLine(0.0f, gap);
    }

    // Подпись слева от элемента, элемент --- фиксированной ширины
    // (доля свободной ширины строки, не меньше min px).
    inline void LabelAndItemWidth(const char* label, float fraction, float minWidth)
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
        const float free = ImGui::GetWindowContentRegionMax().x - ImGui::GetCursorPosX();
        ImGui::SetNextItemWidth(std::max(fraction * free, minWidth));
    }
} // namespace app::layout
