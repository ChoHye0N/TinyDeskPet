#pragma once

// 설정 창 테마 (ui 모듈 내부 전용): 둥근 모서리, 넉넉한 여백, 강조색 하나 (ADR-0016).
// 밝은 테마는 옅은 회색 바탕 위 흰 카드, 어두운 테마는 카드 없이 가는 선으로 줄을 나눔.
// 색은 여기 한곳에 모아 두어 강조색이나 테마를 바꾸기 쉽게 함

#include <imgui.h>

namespace deskpet::ui {

// 직접 그리는 위젯(탭, 카드, 토글, 슬라이더, 아이콘)이 쓰는 색
struct Palette {
    ImU32 windowBg;
    ImU32 card;  // 밝은 테마의 카드 바탕, 팝업(고르기 목록) 바탕
    ImU32 text;
    ImU32 textSecondary;
    ImU32 border;      // 창·카드·입력 칸 테두리
    ImU32 divider;     // 줄 사이 선
    ImU32 frame;       // 선택 버튼 묶음·슬라이더 트랙·버튼 바탕
    ImU32 frameHover;  // 마우스를 올린 탭·버튼
    ImU32 selected;    // 선택된 탭·선택 버튼 바탕
    ImU32 accent;      // 켜진 토글, 슬라이더 채움, 선택된 탭 표시
    ImU32 accentSoft;  // 고르기 목록에서 선택된 항목 바탕
    ImU32 toggleOff;   // 꺼진 토글 트랙
    ImU32 knob;        // 켜진 토글 손잡이
    ImU32 knobOff;     // 꺼진 토글 손잡이
    ImU32 sliderKnob;
};

[[nodiscard]] const Palette& palette(bool dark);

// 모서리·여백·색을 style에 씀 (크기는 96 DPI 기준, 호출한 쪽이 ScaleAllSizes로 키움)
void applyTheme(ImGuiStyle& style, bool dark);

// 기본 글자 크기 (px, 96 DPI)
inline constexpr float kFontSize = 14.0f;
inline constexpr float kSmallFontSize = 12.5f;  // 설정 이름 아래 설명
inline constexpr float kTitleFontSize = 18.0f;

}  // namespace deskpet::ui
