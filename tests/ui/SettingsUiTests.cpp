#include "ui/SettingsUi.h"

#include <gtest/gtest.h>

#include <vector>

using deskpet::core::SizeI;
using deskpet::core::Vec2;
using deskpet::ui::SettingsAction;
using deskpet::ui::SettingsState;
using deskpet::ui::SettingsTab;
using deskpet::ui::SettingsUi;

namespace {

constexpr SizeI kDisplay{1600, 900};
constexpr deskpet::core::RectI kCharacter{1200, 500, 1400, 900};  // 캐릭터가 그려지는 영역
constexpr float kTitleHeight = 44.0f;  // 96 DPI 기준 제목 줄 높이 (SettingsUi.cpp)
// 어두운 테마의 가로 탭 (SettingsUi.cpp): 제목 아래, 왼쪽 여백 10에서 폭 64씩
constexpr float kTopTabHeight = 36.0f;
constexpr float kTopTabWidth = 64.0f;
constexpr float kTopTabLeft = 10.0f;

// 한 프레임 진행하고 그 프레임의 동작을 돌려줌
std::vector<SettingsAction> step(SettingsUi& ui, const SettingsState& state = {}) {
    std::vector<SettingsAction> actions;
    (void)ui.frame(1.0f / 60.0f, kDisplay, state, actions);
    return actions;
}

// 마우스로 한 점을 눌렀다 뗌 (ImGui는 프레임 단위로 입력을 처리하므로 프레임마다 나눔)
std::vector<SettingsAction> click(SettingsUi& ui, Vec2 point, const SettingsState& state = {}) {
    ui.setMousePosition(point);
    (void)step(ui, state);
    ui.setMouseButton(true);
    (void)step(ui, state);
    ui.setMouseButton(false);
    return step(ui, state);
}

}  // namespace

TEST(SettingsUi, Closed_DrawsNothingAndIgnoresMouse) {
    SettingsUi ui;
    std::vector<SettingsAction> actions;
    EXPECT_EQ(ui.frame(1.0f / 60.0f, kDisplay, {}, actions), nullptr);
    EXPECT_FALSE(ui.wantsMouse());
    EXPECT_TRUE(actions.empty());
}

TEST(SettingsUi, Open_IsPlacedBesideTheCharacterInsideTheScreen) {
    SettingsUi ui;
    ui.open(kCharacter);
    std::vector<SettingsAction> actions;
    EXPECT_NE(ui.frame(1.0f / 60.0f, kDisplay, {}, actions), nullptr);
    const auto rect = ui.windowRect();
    EXPECT_LE(rect.right, kCharacter.left);  // 캐릭터 왼쪽
    EXPECT_GE(rect.left, 0);
    EXPECT_GE(rect.top, 0);
    EXPECT_LE(rect.bottom, kDisplay.height);
}

TEST(SettingsUi, NearTheLeftEdge_IsPlacedRightOfTheCharacter) {
    SettingsUi ui;
    ui.open({20, 200, 220, 600});
    (void)step(ui);
    EXPECT_GE(ui.windowRect().left, 220);  // 캐릭터 오른쪽
}

TEST(SettingsUi, MouseOverWindow_IsCapturedOnlyThere) {
    SettingsUi ui;
    ui.open(kCharacter);
    (void)step(ui);
    const auto rect = ui.windowRect();
    ui.setMousePosition({static_cast<float>(rect.left + rect.right) / 2.0f,
                         static_cast<float>(rect.top + rect.bottom) / 2.0f});
    (void)step(ui);
    EXPECT_TRUE(ui.wantsMouse());
    ui.setMousePosition({1500.0f, 850.0f});  // 캐릭터 쪽
    (void)step(ui);
    EXPECT_FALSE(ui.wantsMouse());
}

TEST(SettingsUi, CloseButton_ClosesWindow) {
    SettingsUi ui;
    ui.open(kCharacter);
    (void)step(ui);
    const auto rect = ui.windowRect();
    (void)click(ui, {static_cast<float>(rect.right) - kTitleHeight / 2.0f,
                     static_cast<float>(rect.top) + kTitleHeight / 2.0f});
    EXPECT_FALSE(ui.isOpen());
    // 닫기 버튼 위에서 닫혔어도 마우스를 놓아줌 (남으면 화면 전체가 클릭을 받아 캐릭터를 못 누름)
    EXPECT_FALSE(ui.wantsMouse());
    std::vector<SettingsAction> actions;
    EXPECT_EQ(ui.frame(1.0f / 60.0f, kDisplay, {}, actions), nullptr);
}

TEST(SettingsUi, ClickingTab_SelectsIt) {
    SettingsUi ui;
    ui.open(kCharacter);
    (void)step(ui);
    const auto rect = ui.windowRect();
    // 세 번째 탭(화면): 제목 아래 안쪽 여백 10, 탭 높이 34, 간격 4
    const float y =
        static_cast<float>(rect.top) + kTitleHeight + 10.0f + 2.0f * (34.0f + 4.0f) + 17.0f;
    (void)click(ui, {static_cast<float>(rect.left) + 60.0f, y});
    EXPECT_EQ(ui.tab(), SettingsTab::Display);
}

TEST(SettingsUi, DraggingTitle_MovesWindow) {
    SettingsUi ui;
    ui.open(kCharacter);
    (void)step(ui);
    const auto before = ui.windowRect();
    const Vec2 grab{static_cast<float>(before.left) + 150.0f,
                    static_cast<float>(before.top) + kTitleHeight / 2.0f};
    ui.setMousePosition(grab);
    (void)step(ui);
    ui.setMouseButton(true);
    (void)step(ui);
    ui.setMousePosition({grab.x - 100.0f, grab.y + 50.0f});
    (void)step(ui);
    ui.setMouseButton(false);
    (void)step(ui);
    (void)step(ui);
    EXPECT_EQ(ui.windowRect().left, before.left - 100);
    EXPECT_EQ(ui.windowRect().top, before.top + 50);
}

TEST(SettingsUi, ClickingGraphicsAndAdvancedTabs_SelectsThem) {
    SettingsUi ui;
    ui.open(kCharacter);
    (void)step(ui);
    const auto rect = ui.windowRect();
    const auto tabY = [&](int index) {
        return static_cast<float>(rect.top) + kTitleHeight + 10.0f +
               static_cast<float>(index) * (34.0f + 4.0f) + 17.0f;
    };
    (void)click(ui, {static_cast<float>(rect.left) + 60.0f, tabY(3)});
    EXPECT_EQ(ui.tab(), SettingsTab::Graphics);
    (void)click(ui, {static_cast<float>(rect.left) + 60.0f, tabY(4)});
    EXPECT_EQ(ui.tab(), SettingsTab::Advanced);
}

TEST(SettingsUi, EveryTab_DrawsWithClipLoopSliders) {
    // 탭마다 위젯이 그려지고 (ImGui 단언 없음), 동작 탭은 클립이 있는 동작에만 반복 시작 슬라이더
    SettingsState state;
    state.motions[0].name = "대기";
    state.motions[0].duration = 3.0f;
    state.motions[0].loopStart = 1.5f;
    SettingsUi ui;
    ui.open(kCharacter);
    for (const SettingsTab tab :
         {SettingsTab::Model, SettingsTab::Motion, SettingsTab::Display, SettingsTab::Graphics,
          SettingsTab::Advanced, SettingsTab::About}) {
        ui.selectTab(tab);
        EXPECT_TRUE(step(ui, state).empty());
    }
}

TEST(SettingsUi, GraphicsTab_VsyncToggleEmitsAction) {
    SettingsState state;
    state.vsync = true;
    SettingsUi ui;
    ui.open(kCharacter);
    ui.selectTab(SettingsTab::Graphics);
    (void)step(ui, state);
    const auto rect = ui.windowRect();
    // 첫 카드의 스위치(폭 36, 높이 20): 오른쪽은 내용 여백 12 + 카드 여백 12 안쪽 (세로 스크롤
    // 막대 10이 생겨도 닿도록 5 더 안쪽). 위는 내용 여백 4, 탭 이름 18, 간격 8, 카드 여백 2, 줄
    // 여백 10 아래
    const Vec2 toggle{static_cast<float>(rect.right) - 12.0f - 12.0f - 18.0f - 5.0f,
                      static_cast<float>(rect.top) + kTitleHeight + 4.0f + 18.0f + 8.0f + 2.0f +
                          10.0f + 16.0f};
    const auto actions = click(ui, toggle, state);
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions[0].kind, SettingsAction::Kind::SetVsync);
    EXPECT_FALSE(actions[0].flag);
}

TEST(SettingsUi, DarkTheme_TopTabsSelectTabs) {
    // 어두운 테마는 왼쪽 세로 탭 대신 제목 아래 가로 탭
    SettingsUi ui;
    ui.setDarkTheme(true);
    ui.open(kCharacter);
    (void)step(ui);
    const auto rect = ui.windowRect();
    const auto tab = [&](int index) {
        return Vec2{static_cast<float>(rect.left) + kTopTabLeft +
                        (static_cast<float>(index) + 0.5f) * kTopTabWidth,
                    static_cast<float>(rect.top) + kTitleHeight + kTopTabHeight / 2.0f};
    };
    (void)click(ui, tab(3));
    EXPECT_EQ(ui.tab(), SettingsTab::Graphics);
    (void)click(ui, tab(0));
    EXPECT_EQ(ui.tab(), SettingsTab::Model);
    (void)click(ui, tab(5));
    EXPECT_EQ(ui.tab(), SettingsTab::About);
}

TEST(SettingsUi, DarkTheme_EveryTabDrawsAndVsyncToggleEmitsAction) {
    SettingsState state;
    state.vsync = true;
    state.motions[0].name = "대기";
    state.motions[0].duration = 3.0f;
    SettingsUi ui;
    ui.setDarkTheme(true);
    ui.open(kCharacter);
    for (const SettingsTab tab :
         {SettingsTab::Model, SettingsTab::Motion, SettingsTab::Display, SettingsTab::Advanced,
          SettingsTab::About, SettingsTab::Graphics}) {
        ui.selectTab(tab);
        EXPECT_TRUE(step(ui, state).empty());
    }
    const auto rect = ui.windowRect();
    // 첫 줄 스위치: 내용 여백 16 안쪽 (스크롤 막대가 생겨도 닿도록 5 더 안쪽), 탭 아래 내용 여백 4,
    // 줄 여백 10 아래
    const Vec2 toggle{static_cast<float>(rect.right) - 16.0f - 18.0f - 5.0f,
                      static_cast<float>(rect.top) + kTitleHeight + kTopTabHeight + 4.0f + 10.0f +
                          16.0f};
    const auto actions = click(ui, toggle, state);
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions[0].kind, SettingsAction::Kind::SetVsync);
    EXPECT_FALSE(actions[0].flag);
}
