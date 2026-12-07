#include "ui/Theme.h"

namespace deskpet::ui {
namespace {

// 0xRRGGBB (+ 알파) → ImGui 색 (ImU32는 ABGR 순서)
constexpr ImU32 rgb(unsigned value, unsigned alpha = 0xFF) {
    return IM_COL32((value >> 16U) & 0xFFU, (value >> 8U) & 0xFFU, value & 0xFFU, alpha);
}

ImVec4 toVec4(ImU32 color) {
    return ImGui::ColorConvertU32ToFloat4(color);
}

// 밝은 테마: 옅은 회색 바탕 + 흰 카드, 분홍 강조 하나
constexpr Palette kLight{
    .windowBg = rgb(0xF3F3F1),
    .card = rgb(0xFFFFFF),
    .text = rgb(0x1F1F1D),
    .textSecondary = rgb(0x6B6A65),
    .border = rgb(0xE2E1DC),
    .divider = rgb(0xEEEDE8),
    .frame = rgb(0xEFEEEA),
    .frameHover = rgb(0xE6E5E0),
    .selected = rgb(0xFFFFFF),
    .accent = rgb(0xD4537E),
    .accentSoft = rgb(0xFBEAF0),
    .toggleOff = rgb(0xC9C8C2),
    .knob = rgb(0xFFFFFF),
    .knobOff = rgb(0xFFFFFF),
    .sliderKnob = rgb(0xD4537E),
};

// 어두운 테마 (Windows 앱 모드가 어둡게일 때): 거의 검은 바탕, 카드 없이 선으로만 나눔
constexpr Palette kDark{
    .windowBg = rgb(0x18181A),
    .card = rgb(0x202023),
    .text = rgb(0xEDEDEF),
    .textSecondary = rgb(0x8A8A92),
    .border = rgb(0x2C2C30),
    .divider = rgb(0x26262A),
    .frame = rgb(0x232327),
    .frameHover = rgb(0x2E2E33),
    .selected = rgb(0x36363C),
    .accent = rgb(0xF08CB0),
    .accentSoft = rgb(0x3A2430),
    .toggleOff = rgb(0x3A3A40),
    .knob = rgb(0x18181A),
    .knobOff = rgb(0x8A8A92),
    .sliderKnob = rgb(0xEDEDEF),
};

}  // namespace

const Palette& palette(bool dark) {
    return dark ? kDark : kLight;
}

void applyTheme(ImGuiStyle& style, bool dark) {
    style = ImGuiStyle();
    style.WindowRounding = 12.0f;
    style.ChildRounding = 8.0f;
    style.FrameRounding = 8.0f;
    style.PopupRounding = 8.0f;
    style.GrabRounding = 8.0f;
    style.ScrollbarRounding = 8.0f;
    style.WindowBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;  // 카드 테두리 (테두리를 켠 자식 창만)
    style.WindowPadding = {16.0f, 14.0f};
    style.FramePadding = {10.0f, 5.0f};
    style.ItemSpacing = {8.0f, 8.0f};
    style.ItemInnerSpacing = {8.0f, 6.0f};
    style.ScrollbarSize = 10.0f;
    style.FontSizeBase = kFontSize;

    const Palette& p = palette(dark);
    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = toVec4(p.text);
    c[ImGuiCol_TextDisabled] = toVec4(p.textSecondary);
    c[ImGuiCol_WindowBg] = toVec4(p.windowBg);
    c[ImGuiCol_ChildBg] = toVec4(rgb(0, 0));
    c[ImGuiCol_PopupBg] = toVec4(p.card);
    c[ImGuiCol_Border] = toVec4(p.border);
    c[ImGuiCol_BorderShadow] = toVec4(rgb(0, 0));
    c[ImGuiCol_FrameBg] = toVec4(dark ? p.frame : p.card);
    c[ImGuiCol_FrameBgHovered] = toVec4(p.frameHover);
    c[ImGuiCol_FrameBgActive] = toVec4(p.frameHover);
    c[ImGuiCol_Button] = toVec4(p.frame);
    c[ImGuiCol_ButtonHovered] = toVec4(p.frameHover);
    c[ImGuiCol_ButtonActive] = toVec4(p.selected);
    c[ImGuiCol_Header] = toVec4(p.accentSoft);
    c[ImGuiCol_HeaderHovered] = toVec4(p.frameHover);
    c[ImGuiCol_HeaderActive] = toVec4(p.accentSoft);
    c[ImGuiCol_ScrollbarBg] = toVec4(rgb(0, 0));
    c[ImGuiCol_ScrollbarGrab] = toVec4(p.border);
    c[ImGuiCol_ScrollbarGrabHovered] = toVec4(p.textSecondary);
    c[ImGuiCol_ScrollbarGrabActive] = toVec4(p.textSecondary);
    c[ImGuiCol_CheckMark] = toVec4(p.accent);
    c[ImGuiCol_SliderGrab] = toVec4(p.accent);
    c[ImGuiCol_SliderGrabActive] = toVec4(p.accent);
    c[ImGuiCol_Separator] = toVec4(p.divider);
    c[ImGuiCol_NavCursor] = toVec4(p.accent);
}

}  // namespace deskpet::ui
