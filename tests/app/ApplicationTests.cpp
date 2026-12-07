#include "anim/AnimTestModels.h"
#include "app/Application.h"
#include "app/Fakes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

using deskpet::app::Application;
using deskpet::app::ExitCode;
using deskpet::app::MenuCommand;
using deskpet::character::State;
using deskpet::core::AppConfig;
using deskpet::core::PointI;
using deskpet::core::Vec2;
using deskpet::renderer::FrameResult;
using deskpet::testing::FakeRenderer;
using deskpet::testing::FakeRendererState;
using deskpet::testing::FakeWindow;
using deskpet::testing::FakeWindowState;
using deskpet::testing::makeFakeTime;

namespace core = deskpet::core;

namespace {

class ApplicationTest : public ::testing::Test {
protected:
    ApplicationTest() {
        config_.window.width = 200;
        config_.window.height = 200;
        config_.window.marginRight = 40;
        window_.workArea = {0, 0, 1920, 1040};
    }

    // 가짜 창·렌더러·시간을 주입한 Application을 만듭니다.
    std::unique_ptr<Application> makeApp() {
        return std::make_unique<Application>(config_, std::make_unique<FakeWindow>(window_),
                                             std::make_unique<FakeRenderer>(renderer_),
                                             makeFakeTime());
    }

    AppConfig config_;
    FakeWindowState window_;
    FakeRendererState renderer_;
};

// 작업 영역 1920x1040, 창 200x200, 오른쪽 여백 40일 때 시작 위치
constexpr PointI kStartTopLeft{1920 - 40 - 200, 1040 - 200};  // (1680, 840) 캐릭터 상자 좌상단
constexpr Vec2 kStartFeet{1920.0f - 40.0f - 100.0f, 1040.0f};  // (1780, 1040)

}  // namespace

namespace {

// 캐릭터 상자 (화면 좌표). 창은 이제 작업 영역 전체(오버레이)라 창 위치 대신 상자로 확인 (ADR-0011)
PointI boxTopLeft(const Application& app) {
    const core::RectI box = app.characterRect();
    return {box.left, box.top};
}

core::SizeI boxSize(const Application& app) {
    const core::RectI box = app.characterRect();
    return {box.width(), box.height()};
}

}  // namespace

TEST_F(ApplicationTest, WindowCreateFailure_ReturnsInitFailedWithoutRenderer) {
    window_.createResult = false;
    auto app = makeApp();

    EXPECT_EQ(app->run(), static_cast<int>(ExitCode::InitializationFailed));
    EXPECT_FALSE(renderer_.initialized);
    EXPECT_EQ(renderer_.renderCount, 0U);
}

TEST_F(ApplicationTest, RendererInitFailure_ReturnsInitFailed) {
    renderer_.initializeResult = false;
    auto app = makeApp();

    EXPECT_EQ(app->run(), static_cast<int>(ExitCode::InitializationFailed));
    EXPECT_FALSE(window_.shown);
}

TEST_F(ApplicationTest, Startup_PlacesCharacterAtBottomRightOnGround) {
    window_.pollsBeforeQuit = 2;
    auto app = makeApp();

    EXPECT_EQ(app->run(), static_cast<int>(ExitCode::Ok));
    EXPECT_TRUE(window_.shown);
    EXPECT_EQ(boxTopLeft(*app), kStartTopLeft);
    // 창은 작업 영역 전체를 덮는 오버레이
    EXPECT_EQ(window_.position, (PointI{0, 0}));
    EXPECT_EQ(window_.size, (core::SizeI{1920, 1040}));
    EXPECT_EQ(app->character().state(), State::Idle);
    EXPECT_EQ(app->character().position(), kStartFeet);
    EXPECT_TRUE(renderer_.shutdownCalled);
}

TEST_F(ApplicationTest, Startup_SetsHitRegionInsideWindow) {
    window_.pollsBeforeQuit = 1;
    auto app = makeApp();
    (void)app->run();

    const core::RectI hit = app->visibleRect();
    EXPECT_GT(hit.width(), 0);
    EXPECT_GT(hit.height(), 0);
    EXPECT_GE(hit.left, 0);
    EXPECT_GE(hit.top, 0);
    EXPECT_LE(hit.right, 200);
    EXPECT_LE(hit.bottom, 200);
}

TEST_F(ApplicationTest, QuitEvent_ExitsBeforeRendering) {
    window_.frames.push_back({core::QuitRequestedEvent{}});
    auto app = makeApp();

    EXPECT_EQ(app->run(), static_cast<int>(ExitCode::Ok));
    EXPECT_EQ(renderer_.renderCount, 0U);
}

TEST_F(ApplicationTest, RendersSceneWithPlaceholderInsideViewport) {
    window_.pollsBeforeQuit = 3;
    auto app = makeApp();
    (void)app->run();

    ASSERT_EQ(renderer_.renderCount, 2U);
    const auto& scene = renderer_.lastScene;
    EXPECT_EQ(scene.viewport, (core::SizeI{1920, 1040}));  // 오버레이 전체
    // 슬라임은 캐릭터 상자(좌상단 1680, 840, 200×200) 안, 오버레이 좌표로
    EXPECT_FLOAT_EQ(scene.placeholder.center.x, 1680.0f + 100.0f);
    EXPECT_GT(scene.placeholder.radiusX, 0.0f);
    EXPECT_LT(scene.placeholder.center.y + scene.placeholder.radiusY, 1040.0f);
    EXPECT_GT(scene.placeholder.center.y - scene.placeholder.radiusY, 840.0f);
}

TEST_F(ApplicationTest, Drag_WindowFollowsPointer) {
    // 발보다 40px 위를 잡고 (-80, -100) 만큼 끌기
    window_.frames.push_back({core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    window_.frames.push_back({core::PointerMoveEvent{{1700.0f, 900.0f}}});
    window_.pollsBeforeQuit = 3;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(app->character().state(), State::Dragged);
    // 발 = (1700, 940) → 상자 좌상단 = (1600, 740). 창(오버레이)은 그대로
    EXPECT_EQ(boxTopLeft(*app), (PointI{1600, 740}));
    EXPECT_EQ(window_.position, (PointI{0, 0}));
}

TEST_F(ApplicationTest, DragAndRelease_FallsBackToGround) {
    window_.frames.push_back({core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    window_.frames.push_back({core::PointerMoveEvent{{1700.0f, 500.0f}}});
    for (int i = 0; i < 12; ++i) {
        window_.frames.push_back({});  // 0.2초 멈춤 → 던지기 없이 떨어뜨림 (FR-16)
    }
    window_.frames.push_back({core::PointerUpEvent{{1700.0f, 500.0f}, core::MouseButton::Left}});
    window_.pollsBeforeQuit = 180;  // 3초면 충분히 착지
    std::vector<PointI> history;
    const Application* running = nullptr;
    window_.onPoll = [&](int, FakeWindowState&) {
        if (running != nullptr) {
            history.push_back(boxTopLeft(*running));
        }
    };
    auto app = makeApp();
    running = app.get();
    (void)app->run();

    EXPECT_EQ(app->character().state(), State::Idle);
    EXPECT_FLOAT_EQ(app->character().position().y, 1040.0f);
    EXPECT_EQ(boxTopLeft(*app), (PointI{1600, 840}));

    // 낙하하는 동안 상자가 아래로만 움직였는지 확인. 놓은 지점: 발 (1700, 540) → 상자 (1600, 340)
    const auto releaseIt = std::find(history.begin(), history.end(), PointI{1600, 340});
    ASSERT_NE(releaseIt, history.end());
    EXPECT_TRUE(std::is_sorted(releaseIt, history.end(),
                               [](const PointI& a, const PointI& b) { return a.y < b.y; }));
}

TEST_F(ApplicationTest, PressWithoutAlwaysOnTop_BringsWindowToFront) {
    // 항상 위를 끄면 다른 창 뒤로 갈 수 있음 → 펫을 누르면 앞으로 (포커스는 빼앗지 않음).
    // 항상 위면 이미 맨 위라 부르지 않음
    for (const bool alwaysOnTop : {false, true}) {
        config_.window.alwaysOnTop = alwaysOnTop;
        window_.pollCount = 0;
        window_.bringToFrontCount = 0;
        window_.frames.clear();
        window_.frames.push_back(
            {core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
        window_.frames.push_back(
            {core::PointerUpEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
        window_.pollsBeforeQuit = 4;
        auto app = makeApp();
        (void)app->run();
        EXPECT_EQ(window_.bringToFrontCount, alwaysOnTop ? 0 : 1) << alwaysOnTop;
    }
}

TEST_F(ApplicationTest, DoubleClick_Jumps) {
    window_.frames.push_back({core::DoubleClickEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    window_.pollsBeforeQuit = 5;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(app->character().state(), State::Airborne);
    EXPECT_LT(app->character().position().y, 1040.0f);
}

TEST_F(ApplicationTest, RightClick_ShowsMenuAndQuitSelectionExits) {
    window_.frames.push_back({core::PointerUpEvent{{1780.0f, 1000.0f}, core::MouseButton::Right}});
    window_.menuChoice = static_cast<int>(MenuCommand::Quit);
    auto app = makeApp();

    EXPECT_EQ(app->run(), static_cast<int>(ExitCode::Ok));
    EXPECT_EQ(window_.menuShownCount, 1);
    EXPECT_EQ(renderer_.renderCount, 0U);

    const auto& menu = window_.lastMenu;
    const bool hasQuit = std::any_of(menu.begin(), menu.end(), [](const auto& item) {
        return item.id == static_cast<int>(MenuCommand::Quit) && item.enabled;
    });
    EXPECT_TRUE(hasQuit);
}

// ---------------------------------------------------------------------------
// 캐릭터 크기 조절 (FR-06)
// ---------------------------------------------------------------------------

TEST_F(ApplicationTest, ContextMenu_HasOnlyEssentialItems) {
    // 크기·모델 정보·모델 열기는 설정 창으로 옮김. 메뉴는 설정·위치 초기화·숨기기·종료만
    window_.frames.push_back({core::PointerUpEvent{{1780.0f, 1000.0f}, core::MouseButton::Right}});
    window_.pollsBeforeQuit = 2;
    auto app = makeApp();
    (void)app->run();

    std::vector<int> ids;
    for (const auto& item : window_.lastMenu) {
        if (!item.separator) {
            ids.push_back(item.id);
            EXPECT_TRUE(item.enabled) << item.label;
        }
    }
    EXPECT_EQ(ids, (std::vector<int>{static_cast<int>(MenuCommand::Settings),
                                     static_cast<int>(MenuCommand::ResetPosition),
                                     static_cast<int>(MenuCommand::ToggleVisible),
                                     static_cast<int>(MenuCommand::Quit)}));
}

TEST_F(ApplicationTest, SettingsScale_EnlargesBoxAndKeepsFeetOnGround) {
    using Kind = deskpet::ui::SettingsAction::Kind;
    window_.pollsBeforeQuit = 3;
    Application* appPtr = nullptr;
    window_.onPoll = [&](int poll, FakeWindowState&) {
        if (poll == 1 && appPtr != nullptr) {
            appPtr->applySettingsAction({Kind::SetScale, 0, {}, 110, false});
        }
    };
    auto app = makeApp();
    appPtr = app.get();
    (void)app->run();

    EXPECT_EQ(app->scalePercent(), 110);
    EXPECT_EQ(boxSize(*app), (core::SizeI{220, 220}));
    EXPECT_EQ(window_.size, (core::SizeI{1920, 1040}));  // 창(오버레이)은 그대로
    EXPECT_EQ(boxTopLeft(*app).y + 220, 1040);           // 발은 그대로 바닥에
    EXPECT_FLOAT_EQ(app->character().position().x, kStartFeet.x);
}

TEST_F(ApplicationTest, SettingsScale_IsClampedToRange) {
    using Kind = deskpet::ui::SettingsAction::Kind;
    auto app = makeApp();
    app->applySettingsAction({Kind::SetScale, 0, {}, 400, false});
    EXPECT_EQ(app->scalePercent(), 200);
    EXPECT_EQ(boxSize(*app), (core::SizeI{400, 400}));
    app->applySettingsAction({Kind::SetScale, 0, {}, 5, false});
    EXPECT_EQ(app->scalePercent(), 10);
    EXPECT_EQ(boxSize(*app), (core::SizeI{20, 20}));
}

TEST_F(ApplicationTest, SavedScale_IsRestoredSnappedToStepAndCombinedWithDpi) {
    config_.state.scale = 137;  // 10% 단위로 맞춤 → 140%
    window_.dpiScale = 1.5f;
    window_.pollsBeforeQuit = 2;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(app->scalePercent(), 140);
    EXPECT_EQ(boxSize(*app), (core::SizeI{420, 420}));            // 200 × 1.5 × 1.4
    EXPECT_EQ(renderer_.initialSize, (core::SizeI{1920, 1040}));  // 렌더러는 오버레이 크기
    EXPECT_EQ(boxTopLeft(*app).y + 420, 1040);
}

TEST_F(ApplicationTest, RendererFatal_ReturnsRendererFailed) {
    renderer_.results = {FrameResult::Ok, FrameResult::Fatal};
    auto app = makeApp();

    EXPECT_EQ(app->run(), static_cast<int>(ExitCode::RendererFailed));
    EXPECT_EQ(renderer_.renderCount, 2U);
}

TEST_F(ApplicationTest, DeviceRecovered_KeepsRunning) {
    renderer_.results = {FrameResult::DeviceRecovered, FrameResult::Ok};
    window_.pollsBeforeQuit = 4;
    auto app = makeApp();

    EXPECT_EQ(app->run(), static_cast<int>(ExitCode::Ok));
    EXPECT_EQ(renderer_.renderCount, 3U);
}

TEST_F(ApplicationTest, WorkAreaChanged_MovesCharacterToNewGround) {
    // 두 번째 poll 직전에 작업 표시줄이 올라온 상황을 흉내 냄
    window_.onPoll = [](int pollIndex, FakeWindowState& state) {
        if (pollIndex == 1) {
            state.workArea.bottom = 900;
        }
    };
    window_.frames.push_back({});
    window_.frames.push_back({core::WorkAreaChangedEvent{}});
    window_.pollsBeforeQuit = 5;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(app->character().state(), State::Idle);
    EXPECT_FLOAT_EQ(app->character().position().y, 900.0f);
    EXPECT_EQ(boxTopLeft(*app).y, 900 - 200);
    EXPECT_EQ(window_.size, (core::SizeI{1920, 900}));  // 오버레이도 새 작업 영역으로
}

TEST_F(ApplicationTest, ConfigOptions_ArePassedToRenderer) {
    config_.renderer.vsync = false;
    config_.renderer.debugLayer = true;
    config_.renderer.msaa = 2;
    config_.renderer.outline = core::OutlineMode::All;
    window_.pollsBeforeQuit = 1;
    auto app = makeApp();
    (void)app->run();

    EXPECT_FALSE(renderer_.options.vsync);
    EXPECT_TRUE(renderer_.options.debugLayer);
    EXPECT_EQ(renderer_.options.msaaSamples, 2);
    EXPECT_EQ(renderer_.options.outline, core::OutlineMode::All);
}

TEST_F(ApplicationTest, OutlineAuto_UsesModelOutlineOrSilhouette) {
    // 자동: 모델에 외곽선 정보(재질별 굵기)가 있으면 모델 지정, 없으면 화면 실루엣 외곽만.
    // 실루엣 두께(px)는 상자 높이 × 외곽선 두께에 비례
    const auto run = [&](float materialOutline, deskpet::core::OutlineMode mode, int scale) {
        auto model = std::make_shared<deskpet::model::Model>(deskpet::test::makeSkeletonModel());
        model->materials.resize(1);
        model->materials[0].outlineWidth = materialOutline;
        config_.renderer.outline = mode;
        config_.renderer.outlineScale = scale;
        renderer_.lastScene = {};
        renderer_.renderCount = 0;
        window_.pollCount = 0;  // 가짜 창은 poll 횟수가 이어지므로 실행마다 처음부터
        window_.pollsBeforeQuit = 3;
        auto app = makeApp();
        app->setModel(model);
        (void)app->run();
        EXPECT_GT(renderer_.renderCount, 0U);
        return std::pair{renderer_.options.outline, renderer_.lastScene.silhouetteWidth};
    };
    using deskpet::core::OutlineMode;
    const auto [withInfo, withInfoWidth] = run(0.004f, OutlineMode::Auto, 100);
    EXPECT_EQ(withInfo, OutlineMode::Model);
    EXPECT_FLOAT_EQ(withInfoWidth, 0.0f);

    const auto [without, width] = run(0.0f, OutlineMode::Auto, 100);
    EXPECT_EQ(without, OutlineMode::Off);  // 메시 외곽선은 그리지 않고
    EXPECT_GT(width, 0.5f);                // 화면 실루엣
    const auto [thick, thickWidth] = run(0.0f, OutlineMode::Silhouette, 200);
    EXPECT_EQ(thick, OutlineMode::Off);
    EXPECT_NEAR(thickWidth, width * 2.0f, 1e-4f);
    EXPECT_FLOAT_EQ(run(0.0f, OutlineMode::Silhouette, 0).second, 0.0f);  // 두께 0%
    const auto [all, allWidth] = run(0.0f, OutlineMode::All, 100);
    EXPECT_EQ(all, OutlineMode::All);
    EXPECT_FLOAT_EQ(allWidth, 0.0f);
}

// ---------------------------------------------------------------------------
// VRM 모델 표시 (ADR-0008)
// ---------------------------------------------------------------------------

namespace {

std::shared_ptr<const deskpet::model::Model> makeHumanoidModel() {
    auto model = std::make_shared<deskpet::model::Model>();
    model->vertices.resize(3);
    model->indices = {0, 1, 2};
    model->bounds = {{-0.75f, 0.0f, -0.15f}, {0.75f, 1.6f, 0.15f}};
    return model;
}

}  // namespace

TEST_F(ApplicationTest, WithoutModel_RendersPlaceholderOnly) {
    window_.pollsBeforeQuit = 2;
    auto app = makeApp();
    (void)app->run();

    EXPECT_TRUE(renderer_.lastScene.placeholder.visible);
    EXPECT_EQ(renderer_.lastScene.character.model, nullptr);
}

TEST_F(ApplicationTest, WithModel_RendersModelInsteadOfPlaceholder) {
    window_.pollsBeforeQuit = 2;
    const auto model = makeHumanoidModel();
    auto app = makeApp();
    app->setModel(model);
    (void)app->run();

    const auto& scene = renderer_.lastScene;
    EXPECT_FALSE(scene.placeholder.visible);
    EXPECT_EQ(scene.character.model, model.get());

    // 발 중앙(0,0,0)이 캐릭터 상자 아래 가운데로 투영됨 (오버레이 픽셀)
    const auto clip = deskpet::core::transform({0.0f, 0.0f, 0.0f}, scene.character.viewProjection);
    const float px = (clip.x / clip.w + 1.0f) * 0.5f * 1920.0f;
    const float py = (1.0f - clip.y / clip.w) * 0.5f * 1040.0f;
    const core::RectI box = app->characterRect();
    EXPECT_NEAR(px, static_cast<float>(box.left + box.right) * 0.5f, 0.5f);
    EXPECT_NEAR(py, static_cast<float>(box.bottom), 0.5f);

    // 서 있을 때(돌지 않음) 카메라는 모델 정면 +Z 쪽 (림·MatCap 계산용)
    EXPECT_NEAR(scene.character.viewDirection.x, 0.0f, 1e-6f);
    EXPECT_NEAR(scene.character.viewDirection.z, 1.0f, 1e-6f);
}

TEST_F(ApplicationTest, WithModel_HitRegionCoversProjectedModel) {
    window_.pollsBeforeQuit = 1;
    auto app = makeApp();
    app->setModel(makeHumanoidModel());
    (void)app->run();

    // T포즈(폭 1.5 > 키 1.6 × 창 비율 1)라 거의 창 전체 폭을 차지. 걸을 때 돌린 몸까지 담으므로
    // 상자를 조금 넘을 수 있음 (크기는 서 있는 자세로 맞춤)
    const core::RectI hit = app->visibleRect();
    EXPECT_GE(hit.left, -20);
    EXPECT_LE(hit.right, 220);
    EXPECT_GT(hit.width(), 180);
    EXPECT_GT(hit.height(), 150);
    EXPECT_LE(hit.bottom, 200);
}

// ---------------------------------------------------------------------------
// 트레이 아이콘 (FR-18)
// ---------------------------------------------------------------------------

TEST_F(ApplicationTest, Startup_ShowsTrayIcon) {
    window_.pollsBeforeQuit = 1;
    auto app = makeApp();
    (void)app->run();
    EXPECT_EQ(window_.trayTooltip, "TinyDeskPet");
}

TEST_F(ApplicationTest, TrayMenu_SharesContextMenuItems) {
    window_.frames.push_back({core::TrayMenuRequestedEvent{{1900, 1060}}});
    window_.pollsBeforeQuit = 2;
    auto app = makeApp();
    (void)app->run();

    ASSERT_EQ(window_.menuShownCount, 1);
    const auto& menu = window_.lastMenu;
    EXPECT_TRUE(std::any_of(menu.begin(), menu.end(), [](const auto& item) {
        return item.id == static_cast<int>(MenuCommand::ToggleVisible);
    }));
    EXPECT_TRUE(std::any_of(menu.begin(), menu.end(), [](const auto& item) {
        return item.id == static_cast<int>(MenuCommand::Quit);
    }));
}

TEST_F(ApplicationTest, ToggleVisible_HidesAndStopsRenderingThenShowsAgain) {
    window_.menuChoice = static_cast<int>(MenuCommand::ToggleVisible);
    window_.frames.push_back({core::TrayMenuRequestedEvent{{1900, 1060}}});  // 숨기기
    for (int i = 0; i < 5; ++i) {
        window_.frames.push_back({});
    }
    std::size_t rendersWhileHidden = 0;
    window_.onPoll = [&](int pollIndex, FakeWindowState& state) {
        if (pollIndex == 5) {
            EXPECT_FALSE(state.visible);
            rendersWhileHidden = renderer_.renderCount;
            state.frames.push_front({core::TrayMenuRequestedEvent{{1900, 1060}}});  // 보이기
        }
    };
    window_.pollsBeforeQuit = 10;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(rendersWhileHidden, 0U);  // 첫 프레임에 바로 숨김 → 렌더링 없음
    EXPECT_GE(window_.waitCount, 4);
    EXPECT_TRUE(window_.visible);
    EXPECT_GT(renderer_.renderCount, 0U);
}

// ---------------------------------------------------------------------------
// 고 DPI (DEBT-01)
// ---------------------------------------------------------------------------

TEST_F(ApplicationTest, StartupDpiScale_ScalesWindowAndRenderer) {
    window_.dpiScale = 1.5f;
    window_.pollsBeforeQuit = 2;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(boxSize(*app), (core::SizeI{300, 300}));
    EXPECT_EQ(renderer_.initialSize, (core::SizeI{1920, 1040}));
    EXPECT_EQ(renderer_.lastScene.viewport, (core::SizeI{1920, 1040}));
    // 발은 그대로 바닥에, 창 아래쪽이 바닥에 맞음
    EXPECT_EQ(boxTopLeft(*app).y + 300, 1040);
}

TEST_F(ApplicationTest, DpiChanged_ResizesWindowAndRendererKeepingFeet) {
    window_.frames.push_back({core::DpiChangedEvent{2.0f}});
    window_.pollsBeforeQuit = 3;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(boxSize(*app), (core::SizeI{400, 400}));
    EXPECT_EQ(renderer_.lastScene.viewport, (core::SizeI{1920, 1040}));
    // 발 높이는 그대로. 커진 슬라임이 오른쪽 화면 끝(1920)을 넘지 않을 만큼만 안쪽으로 밀림
    // (FR-17). 창의 투명한 여백은 화면 밖으로 나가도 됨
    EXPECT_EQ(boxTopLeft(*app).y, 1040 - 400);
    EXPECT_LE(boxTopLeft(*app).x + app->visibleRect().right, 1920);
    EXPECT_LT(boxTopLeft(*app).x, 1780 - 200);  // 발(1780)이 그대로면 넘치므로 안쪽으로 밀림
    EXPECT_LE(app->visibleRect().right, 400);
    EXPECT_GT(app->visibleRect().width(), 200);
}

// ---------------------------------------------------------------------------
// 화면 경계 (FR-17)
// ---------------------------------------------------------------------------

TEST_F(ApplicationTest, DraggedPastDesktopEdge_StaysInsideAfterRelease) {
    window_.frames.push_back({core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    window_.frames.push_back({core::PointerMoveEvent{{2500.0f, 1000.0f}}});
    for (int i = 0; i < 12; ++i) {
        window_.frames.push_back({});
    }
    window_.frames.push_back({core::PointerUpEvent{{2500.0f, 1000.0f}, core::MouseButton::Left}});
    window_.pollsBeforeQuit = 60;
    auto app = makeApp();
    (void)app->run();

    // 막는 기준은 창이 아니라 그려지는 영역: 그 오른쪽 끝이 모니터 끝에 맞음.
    // 창의 투명한 여백은 화면 밖으로 나가도 됨 (창 반폭으로 막으면 끝에서 멈춰 보임)
    const int visibleRight = boxTopLeft(*app).x + app->wallRect().right;
    EXPECT_LE(visibleRight, 1920);
    EXPECT_GE(visibleRight, 1918);
    EXPECT_GT(boxTopLeft(*app).x + 200, 1920);
}

TEST_F(ApplicationTest, ModelDraggedPastLeftEdge_VisibleEdgeMeetsDesktopEdge) {
    window_.frames.push_back({core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    window_.frames.push_back({core::PointerMoveEvent{{-500.0f, 1000.0f}}});
    for (int i = 0; i < 12; ++i) {
        window_.frames.push_back({});
    }
    window_.frames.push_back({core::PointerUpEvent{{-500.0f, 1000.0f}, core::MouseButton::Left}});
    window_.pollsBeforeQuit = 60;
    auto app = makeApp();
    app->setModel(std::make_shared<deskpet::model::Model>(deskpet::test::makeSkeletonModel()));
    (void)app->run();

    const int visibleLeft = boxTopLeft(*app).x + app->wallRect().left;
    EXPECT_GE(visibleLeft, 0);
    EXPECT_LE(visibleLeft, 2);
}

TEST_F(ApplicationTest, ModelAtEdge_WallFollowsCurrentMotion) {
    // 벽은 지금 동작의 그려지는 폭: 서 있을 때는 몸 끝이 화면 끝에 닿고 (모든 동작 중 가장 넓은
    // 폭으로 막으면 그만큼 떠 보임), 팔을 벌리는 끌기 자세로 바뀌면 화면 안으로 밀려 들어옴
    Application* appPtr = nullptr;
    int idleRight = 0;
    int idleWidth = 0;
    int allWidth = 0;
    window_.onPoll = [&](int poll, FakeWindowState& state) {
        if (appPtr == nullptr) {
            return;
        }
        if (poll == 1) {
            state.frames.push_back(
                {core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
            state.frames.push_back({core::PointerMoveEvent{{2500.0f, 1040.0f}}});
        } else if (poll == 20) {  // 멈춘 뒤 놓음 (던지지 않게)
            state.frames.push_back(
                {core::PointerUpEvent{{2500.0f, 1040.0f}, core::MouseButton::Left}});
        } else if (poll == 60) {  // 바닥에 서 있음
            idleRight = appPtr->characterRect().left + appPtr->wallRect().right;
            idleWidth = appPtr->wallRect().width();
            allWidth = appPtr->visibleRect().width();
            const Vec2 grab{static_cast<float>(appPtr->characterRect().left + 50), 1000.0f};
            state.frames.push_back({core::PointerDownEvent{grab, core::MouseButton::Left}});
            state.frames.push_back({core::PointerMoveEvent{{grab.x + 20.0f, grab.y - 10.0f}}});
        }
    };
    window_.pollsBeforeQuit = 90;
    auto app = makeApp();
    appPtr = app.get();
    app->setModel(std::make_shared<deskpet::model::Model>(deskpet::test::makeSkeletonModel()));
    (void)app->run();

    EXPECT_LT(idleWidth, allWidth);
    EXPECT_GE(idleRight, 1918);
    EXPECT_LE(idleRight, 1920);
    ASSERT_EQ(app->character().state(), State::Dragged);
    EXPECT_GT(app->wallRect().width(), idleWidth);
    EXPECT_LE(app->characterRect().left + app->wallRect().right, 1920);
}

// ---------------------------------------------------------------------------
// 변화 없을 때 Present 생략 (DEBT-02)
// ---------------------------------------------------------------------------

TEST_F(ApplicationTest, SkippedFrame_WaitsForEventsInsteadOfSpinning) {
    renderer_.results = {FrameResult::Skipped, FrameResult::Skipped, FrameResult::Ok};
    window_.pollsBeforeQuit = 5;
    auto app = makeApp();

    EXPECT_EQ(app->run(), static_cast<int>(ExitCode::Ok));
    EXPECT_EQ(window_.waitCount, 2);
}

// ---------------------------------------------------------------------------
// 마지막 위치 복원
// ---------------------------------------------------------------------------

TEST_F(ApplicationTest, SavedPosition_IsRestoredAndCharacterFallsToGround) {
    config_.state.lastX = 600;
    config_.state.lastY = 500;
    window_.pollsBeforeQuit = 120;
    auto app = makeApp();
    (void)app->run();

    EXPECT_FLOAT_EQ(app->character().position().x, 600.0f);
    EXPECT_FLOAT_EQ(app->character().position().y, 1040.0f);
}

TEST_F(ApplicationTest, SavedPositionOutsideDesktop_IsIgnored) {
    config_.state.lastX = 5000;  // 모니터가 빠졌거나 해상도가 바뀐 경우
    config_.state.lastY = 500;
    window_.pollsBeforeQuit = 1;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(boxTopLeft(*app), kStartTopLeft);
}

// ---------------------------------------------------------------------------
// 애니메이션 (ADR-0010)
// ---------------------------------------------------------------------------

namespace {

std::shared_ptr<const deskpet::model::Model> makeSkinnedModel() {
    auto model = std::make_shared<deskpet::model::Model>(deskpet::test::makeSkeletonModel());
    // 정수리 정점 (머리 본, 12): 실제 모델처럼 몸 메시가 머리까지 덮게 (화면 크기 = 서 있는 자세)
    deskpet::model::Vertex top;
    top.position = {0.0f, 1.65f, 0.0f};
    top.joints[0] = 12;
    top.weights[0] = 1.0f;
    model->vertices.push_back(top);
    model->bounds = deskpet::model::computeBounds(model->vertices);
    return model;
}

constexpr std::size_t kSurprised = static_cast<std::size_t>(deskpet::model::Expression::Surprised);

}  // namespace

TEST_F(ApplicationTest, DoubleClickWithInteractClip_PlaysItThenIdles) {
    // 상호작용 클립이 있으면 점프 대신 제자리에서 클립 길이만큼 재생 (애니메이션에 상호작용 동작)
    auto clip = std::make_shared<deskpet::model::MotionClip>();
    clip->frameCount = 16;  // 0.5초
    Application::MotionClips clips{};
    clips[static_cast<std::size_t>(deskpet::anim::Motion::Interact)] = clip;
    window_.frames.push_back({core::DoubleClickEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    State during = State::Idle;
    Application* appPtr = nullptr;
    window_.onPoll = [&](int poll, FakeWindowState&) {
        if (poll == 5 && appPtr != nullptr) {
            during = appPtr->character().state();
        }
    };
    window_.pollsBeforeQuit = 60;
    auto app = makeApp();
    appPtr = app.get();
    app->setModel(makeSkinnedModel());
    app->setMotionClips(clips);
    (void)app->run();

    EXPECT_EQ(during, State::Interact);
    EXPECT_EQ(app->character().state(), State::Idle);         // 0.5초 뒤 대기로
    EXPECT_FLOAT_EQ(app->character().position().y, 1040.0f);  // 뛰지 않음
}

TEST_F(ApplicationTest, SkinnedModel_SceneHasSkinMatrixPerBone) {
    window_.pollsBeforeQuit = 3;
    const auto model = makeSkinnedModel();
    auto app = makeApp();
    app->setModel(model);
    (void)app->run();

    EXPECT_EQ(renderer_.lastScene.character.skinMatrices.size(), model->bones.size());
    EXPECT_FLOAT_EQ(renderer_.lastScene.character.expressionWeights[kSurprised], 0.0f);
}

TEST_F(ApplicationTest, IdleMotionClip_IsPlayedWhetherSetBeforeOrAfterModel) {
    // 왼팔을 수직으로 드는 대기 클립 → 손(본 3)이 어깨 위로
    auto clip = std::make_shared<deskpet::model::MotionClip>();
    clip->frameCount = 1;
    clip->track(deskpet::model::HumanBone::LeftUpperArm) = {
        deskpet::core::Quat::axisAngle({0.0f, 0.0f, 1.0f}, 1.5707963f)};
    Application::MotionClips clips{};
    clips[static_cast<std::size_t>(deskpet::anim::Motion::Idle)] = clip;
    const auto model = makeSkinnedModel();
    const auto handY = [&](bool clipsFirst) {
        window_.pollCount = 0;  // 가짜 창은 poll 횟수가 이어지므로 실행마다 처음부터
        window_.pollsBeforeQuit = 2;
        auto app = makeApp();
        if (clipsFirst) {
            app->setMotionClips(clips);
            app->setModel(model);
        } else {
            app->setModel(model);
            app->setMotionClips(clips);
        }
        (void)app->run();
        return deskpet::core::transformPoint(model->bones[3].position,
                                             renderer_.lastScene.character.skinMatrices[3])
            .y;
    };
    EXPECT_GT(handY(true), 1.9f);
    EXPECT_GT(handY(false), 1.9f);
}

TEST_F(ApplicationTest, DraggingModel_ShowsSurprisedExpression) {
    window_.frames.push_back({core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    window_.frames.push_back({core::PointerMoveEvent{{1700.0f, 700.0f}}});
    window_.pollsBeforeQuit = 20;  // 표정도 자세 전환(0.2초)에 맞춰 서서히 바뀜
    auto app = makeApp();
    app->setModel(makeSkinnedModel());
    (void)app->run();

    ASSERT_EQ(app->character().state(), State::Dragged);
    EXPECT_FLOAT_EQ(renderer_.lastScene.character.expressionWeights[kSurprised], 1.0f);
}

TEST_F(ApplicationTest, IdleMotion_AnimatesUnlessDisabled) {
    window_.pollsBeforeQuit = 10;
    auto app = makeApp();
    app->setModel(makeSkinnedModel());
    (void)app->run();
    EXPECT_NE(renderer_.previousScene, renderer_.lastScene);  // 숨쉬기 동작

    config_.animation.idleMotion = false;
    window_.pollCount = 0;
    auto still = makeApp();
    still->setModel(makeSkinnedModel());
    (void)still->run();
    // 대기 중 변화가 없어야 렌더러가 Present를 생략할 수 있음 (DEBT-02)
    EXPECT_EQ(renderer_.previousScene, renderer_.lastScene);
}

// ---------------------------------------------------------------------------
// 픽셀 단위 클릭 통과 (FR-04): 커서 아래 픽셀이 투명하면 클릭을 아래 창으로 넘김
// ---------------------------------------------------------------------------

namespace {

// 창 내부 (100~200, 100~200)만 불투명한 캐릭터
float squareCharacter(core::PointI p) {
    return p.x >= 100 && p.x < 200 && p.y >= 100 && p.y < 200 ? 1.0f : 0.0f;
}

// 매 poll마다 커서를 창 좌상단 + offset에 둠
std::function<void(int, deskpet::testing::FakeWindowState&)> cursorAt(core::PointI offset) {
    return [offset](int, deskpet::testing::FakeWindowState& w) {
        w.cursor = {w.position.x + offset.x, w.position.y + offset.y};
    };
}

}  // namespace

TEST_F(ApplicationTest, CursorOverOpaquePixel_MakesWindowClickable) {
    renderer_.alphaAt = squareCharacter;
    window_.onPoll = cursorAt({150, 150});
    window_.pollsBeforeQuit = 5;
    auto app = makeApp();
    (void)app->run();
    EXPECT_FALSE(window_.clickThrough);
}

TEST_F(ApplicationTest, CursorOverTransparentPixel_PassesClicksThrough) {
    renderer_.alphaAt = squareCharacter;
    window_.onPoll = cursorAt({20, 20});
    window_.pollsBeforeQuit = 5;
    auto app = makeApp();
    (void)app->run();
    EXPECT_TRUE(window_.clickThrough);
}

TEST_F(ApplicationTest, CursorOutsideWindow_PassesClicksThrough) {
    renderer_.alphaAt = [](core::PointI) { return 1.0f; };  // 창 안이 전부 불투명이어도
    window_.onPoll = cursorAt({-50, 150});
    window_.pollsBeforeQuit = 5;
    auto app = makeApp();
    (void)app->run();
    EXPECT_TRUE(window_.clickThrough);
}

TEST_F(ApplicationTest, WhileDragging_StaysClickableOverTransparentPixels) {
    // 끄는 동안 커서가 투명한 곳(캐릭터 가장자리 바깥)으로 가도 계속 이벤트를 받아야 함
    renderer_.alphaAt = squareCharacter;
    window_.frames.push_back({core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    window_.frames.push_back({core::PointerMoveEvent{{1700.0f, 900.0f}}});
    window_.onPoll = cursorAt({20, 20});
    window_.pollsBeforeQuit = 5;
    auto app = makeApp();
    (void)app->run();
    EXPECT_FALSE(window_.clickThrough);
}

TEST_F(ApplicationTest, ClickThroughState_ChangesOnlyWhenNeeded) {
    // 매 프레임 창 스타일을 바꾸지 않음 (같은 상태면 그대로)
    renderer_.alphaAt = squareCharacter;
    window_.onPoll = cursorAt({20, 20});
    window_.pollsBeforeQuit = 20;
    auto app = makeApp();
    (void)app->run();
    EXPECT_LE(window_.clickThroughChanges, 1);
}

// ---------------------------------------------------------------------------
// 화면 전체 오버레이 (ADR-0011)
// ---------------------------------------------------------------------------

TEST_F(ApplicationTest, Overlay_DoesNotMoveWhileCharacterMoves) {
    // 끌어도 창은 그대로, 캐릭터 상자만 움직임 (매 프레임 SetWindowPos 없음)
    window_.frames.push_back({core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    window_.frames.push_back({core::PointerMoveEvent{{900.0f, 600.0f}}});
    window_.pollsBeforeQuit = 4;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(boxTopLeft(*app), (PointI{800, 440}));
    EXPECT_TRUE(window_.positionHistory.empty());
}

TEST_F(ApplicationTest, Overlay_FollowsCharacterToAnotherMonitor) {
    // 오른쪽에 두 번째 모니터. 발이 넘어가면 창이 그 모니터의 작업 영역으로 옮겨감
    window_.monitors = {{0, 0, 1920, 1040}, {1920, 0, 3840, 1040}};
    window_.desktopBounds = {0, 0, 3840, 1080};
    window_.frames.push_back({core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    window_.frames.push_back({core::PointerMoveEvent{{2500.0f, 1000.0f}}});
    window_.pollsBeforeQuit = 4;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(window_.position, (PointI{1920, 0}));
    EXPECT_EQ(window_.size, (core::SizeI{1920, 1040}));
    EXPECT_EQ(renderer_.lastResize, (core::SizeI{1920, 1040}));
    // 상자는 새 오버레이 기준 좌표로 그려짐 (발 x 2500 → 오버레이 안 580)
    EXPECT_FLOAT_EQ(renderer_.lastScene.placeholder.center.x, 2500.0f - 1920.0f);
}

TEST_F(ApplicationTest, Overlay_StartsOnMonitorOfSavedPosition) {
    window_.monitors = {{0, 0, 1920, 1040}, {1920, 0, 3840, 1040}};
    window_.desktopBounds = {0, 0, 3840, 1080};
    config_.state.lastX = 3000;
    config_.state.lastY = 1040;
    window_.pollsBeforeQuit = 2;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(window_.position, (PointI{1920, 0}));
    EXPECT_TRUE(window_.positionHistory.empty());  // 처음부터 그 모니터에 만들어짐
}

TEST_F(ApplicationTest, SceneRegion_FitsCurrentPoseNotFixedMargin) {
    // 렌더러는 3D를 이 영역만 그림 → 대기 중에는 상자 정도라 예전 고정 여유
    // (좌우 0.75배·위로 상자 높이)보다 훨씬 작아야 MSAA 비용이 줄어듦
    window_.pollsBeforeQuit = 3;
    auto app = makeApp();
    app->setModel(makeSkinnedModel());
    (void)app->run();

    const core::RectI region = renderer_.lastScene.sceneRegion;
    const core::RectI box = app->characterRect();  // 오버레이 원점이 (0, 0)이라 좌표가 같음
    EXPECT_LE(region.top, box.top + box.height() / 10);  // 머리까지 (상자 위 여백 2%)
    EXPECT_GE(region.bottom, box.bottom);
    EXPECT_LT(region.width(), box.width() * 3 / 2);
    EXPECT_LT(region.height(), box.height() * 3 / 2);
}

TEST_F(ApplicationTest, SceneRegion_GrowsOnlyWhileLargerMotionPlays) {
    // 끌려 다닐 때 팔을 드는 클립: 그 동작 중에만 영역이 위로 넓어지고 (잘리지 않음), 대기
    // 중에는 상자 정도. 화면 크기(1m당 px)는 클립이 없을 때와 같음
    auto clip = std::make_shared<deskpet::model::MotionClip>();
    clip->frameCount = 1;
    clip->track(deskpet::model::HumanBone::LeftUpperArm) = {
        deskpet::core::Quat::axisAngle({0.0f, 0.0f, 1.0f}, 1.5707963f)};
    Application::MotionClips clips{};
    clips[static_cast<std::size_t>(deskpet::anim::Motion::Dragged)] = clip;
    const auto model = makeSkinnedModel();
    const auto run = [&](bool drag, bool withClip) {
        window_.pollCount = 0;  // 가짜 창은 poll 횟수가 이어지므로 실행마다 처음부터
        renderer_.lastScene = {};
        window_.frames.clear();
        if (drag) {
            window_.frames.push_back(
                {core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
            window_.frames.push_back({core::PointerMoveEvent{{900.0f, 700.0f}}});
        }
        window_.pollsBeforeQuit = 4;
        auto app = makeApp();
        if (withClip) {
            app->setMotionClips(clips);
        }
        app->setModel(model);
        (void)app->run();
        const core::RectI box = app->characterRect();
        const core::RectI region = renderer_.lastScene.sceneRegion;
        const auto& vp = renderer_.lastScene.character.viewProjection;
        const auto a = deskpet::core::transform({0.0f, 0.0f, 0.0f}, vp);
        const auto b = deskpet::core::transform({0.0f, 1.0f, 0.0f}, vp);
        return std::tuple{box, region, a.y / a.w - b.y / b.w};
    };
    const auto [idleBox, idleRegion, idleScale] = run(false, true);
    EXPECT_LT(idleRegion.height(), idleBox.height() * 3 / 2);
    const auto [dragBox, dragRegion, dragScale] = run(true, true);
    EXPECT_LT(dragRegion.top, dragBox.top);  // 든 팔이 상자 위로 나감 → 영역도 위로
    const auto [plainBox, plainRegion, plainScale] = run(false, false);
    EXPECT_NEAR(idleScale, plainScale, 1e-5f);  // 클립을 넣어도 크기 그대로
}

TEST_F(ApplicationTest, SceneRegion_IncludesBonesOutsideBodyEnvelope) {
    // 메시 범위 밖으로 뻗은 본(흔들리는 머리카락 끝 등)도 영역에 들어가야 잘리지 않음
    auto model = std::make_shared<deskpet::model::Model>(deskpet::test::makeSkeletonModel());
    deskpet::model::Bone far;
    far.parent = 1;
    far.position = {1.5f, 1.2f, 0.0f};  // 몸 오른쪽 멀리 (정점 없음 → 경계 상자에 없음)
    model->bones.push_back(far);
    window_.pollsBeforeQuit = 3;
    auto app = makeApp();
    app->setModel(model);
    (void)app->run();

    const auto& scene = renderer_.lastScene;
    const auto clip = deskpet::core::transform(far.position, scene.character.viewProjection);
    const float x = (clip.x / clip.w + 1.0f) * 0.5f * 1920.0f;
    EXPECT_GE(static_cast<float>(std::min(scene.sceneRegion.right, 1920)), std::min(x, 1920.0f));
}

TEST_F(ApplicationTest, Overlay_SpansBothMonitorsWhileCrossingBoundary) {
    // 캐릭터가 두 모니터에 걸치면 오버레이를 두 작업 영역을 합친 크기로 → 양쪽 모두 그려짐
    window_.monitors = {{0, 0, 1920, 1040}, {1920, 0, 3840, 1040}};
    window_.desktopBounds = {0, 0, 3840, 1080};
    window_.frames.push_back({core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    window_.frames.push_back({core::PointerMoveEvent{{1920.0f, 1000.0f}}});  // 발이 경계 위
    window_.pollsBeforeQuit = 4;
    auto app = makeApp();
    (void)app->run();

    EXPECT_EQ(window_.position, (PointI{0, 0}));
    EXPECT_EQ(window_.size, (core::SizeI{3840, 1040}));
    EXPECT_EQ(renderer_.lastScene.viewport, (core::SizeI{3840, 1040}));
}

// ---------------------------------------------------------------------------
// 전체 화면 앱(게임·영상·프레젠테이션)이 있으면 자동으로 숨김
// ---------------------------------------------------------------------------

TEST_F(ApplicationTest, FullscreenApp_HidesPetAndStopsRendering) {
    window_.fullscreenApp = true;
    window_.pollsBeforeQuit = 60;
    auto app = makeApp();
    (void)app->run();

    EXPECT_FALSE(window_.visible);
    EXPECT_LT(renderer_.renderCount, 5U);  // 숨긴 뒤에는 그리지 않음
}

TEST_F(ApplicationTest, FullscreenAppClosed_ShowsPetAgain) {
    window_.fullscreenApp = true;
    window_.onPoll = [](int pollIndex, FakeWindowState& w) {
        if (pollIndex == 60) {
            w.fullscreenApp = false;  // 1초 뒤 게임 종료
        }
    };
    window_.pollsBeforeQuit = 120;
    auto app = makeApp();
    (void)app->run();

    EXPECT_TRUE(window_.visible);
    EXPECT_GT(renderer_.renderCount, 20U);
}

TEST_F(ApplicationTest, UserHidden_StaysHiddenAfterFullscreenAppCloses) {
    // 메뉴로 직접 숨긴 상태는 자동 숨김이 풀려도 그대로
    window_.frames.push_back({core::TrayMenuRequestedEvent{{1800, 1000}}});
    window_.menuChoice = static_cast<int>(MenuCommand::ToggleVisible);
    window_.onPoll = [](int pollIndex, FakeWindowState& w) {
        w.fullscreenApp = pollIndex >= 10 && pollIndex < 60;
    };
    window_.pollsBeforeQuit = 120;
    auto app = makeApp();
    (void)app->run();

    EXPECT_FALSE(window_.visible);
}

// ---------------------------------------------------------------------------
// 커서 바라보기 (LookAt)
// ---------------------------------------------------------------------------

namespace {

// 머리 본(12)의 정면이 화면 기준 어느 쪽을 보는지: 모델 +X(캐릭터 왼쪽) = 화면 오른쪽
float headYawTowardScreenRight(const deskpet::testing::FakeRendererState& renderer) {
    const deskpet::core::Vec3 forward = deskpet::core::transformDirection(
        {0.0f, 0.0f, 1.0f}, renderer.lastScene.character.skinMatrices[12]);
    return forward.x;
}

}  // namespace

TEST_F(ApplicationTest, CursorBesideHead_TurnsHeadTowardCursor) {
    // 시작 상자 (1680, 840) 200x200. 머리보다 왼쪽 화면에 커서 → 캐릭터 오른쪽(−X)을 봄
    window_.onPoll = [](int, deskpet::testing::FakeWindowState& w) { w.cursor = {1500, 860}; };
    window_.pollsBeforeQuit = 60;
    auto app = makeApp();
    app->setModel(makeSkinnedModel());
    (void)app->run();
    EXPECT_LT(headYawTowardScreenRight(renderer_), -0.2f);
}

TEST_F(ApplicationTest, LookAtDisabled_KeepsHeadForward) {
    config_.animation.lookAt = false;
    window_.onPoll = [](int, deskpet::testing::FakeWindowState& w) { w.cursor = {1500, 860}; };
    window_.pollsBeforeQuit = 60;
    auto app = makeApp();
    app->setModel(makeSkinnedModel());
    (void)app->run();
    EXPECT_NEAR(headYawTowardScreenRight(renderer_), 0.0f, 1e-4f);
}

TEST_F(ApplicationTest, CursorFarAway_KeepsHeadForward) {
    window_.onPoll = [](int, deskpet::testing::FakeWindowState& w) { w.cursor = {0, 0}; };
    window_.pollsBeforeQuit = 60;
    auto app = makeApp();
    app->setModel(makeSkinnedModel());
    (void)app->run();
    EXPECT_NEAR(headYawTowardScreenRight(renderer_), 0.0f, 1e-4f);
}

// ---------------------------------------------------------------------------
// 모델 정보·모델 열기·작업 스레드 로딩 (FR-23, M6)
// ---------------------------------------------------------------------------

namespace {

std::shared_ptr<const deskpet::model::Model> makeNamedModel(const std::string& name) {
    auto model = std::make_shared<deskpet::model::Model>(deskpet::test::makeSkeletonModel());
    model->meta.name = name;
    model->meta.author = "Author";
    model->meta.license = "CC_BY";
    return model;
}

}  // namespace

TEST_F(ApplicationTest, LoadModelAsync_ShowsModelOnceLoaded) {
    const auto model = makeNamedModel("Async");
    std::filesystem::path requested;
    auto app = makeApp();
    app->setModelLoader([&](const std::filesystem::path& path) {
        requested = path;
        return model;
    });
    app->loadModelAsync("models/async.vrm");
    app->waitForModelLoad();
    window_.pollsBeforeQuit = 2;
    (void)app->run();

    EXPECT_EQ(requested, std::filesystem::path("models/async.vrm"));
    EXPECT_EQ(renderer_.lastScene.character.model, model.get());
    EXPECT_FALSE(renderer_.lastScene.placeholder.visible);
    EXPECT_EQ(app->modelPath(), std::filesystem::path("models/async.vrm"));
}

TEST_F(ApplicationTest, WhileFirstModelLoads_NothingIsDrawn) {
    // 시작할 때 모델을 읽는 동안 슬라임이 잠깐 보였다가 바뀌지 않도록 아무것도 그리지 않음
    std::promise<void> release;
    std::shared_future<void> released = release.get_future().share();
    auto app = makeApp();
    app->setModelLoader([released](const std::filesystem::path&) {
        released.wait();
        return makeNamedModel("Slow");
    });
    app->loadModelAsync("models/slow.vrm");
    window_.pollsBeforeQuit = 3;
    (void)app->run();
    EXPECT_FALSE(renderer_.lastScene.placeholder.visible);
    EXPECT_EQ(renderer_.lastScene.character.model, nullptr);
    release.set_value();  // 소멸자가 작업을 기다리므로 풀어 줌
}

TEST_F(ApplicationTest, FailedLoad_KeepsCurrentModel) {
    const auto current = makeNamedModel("Current");
    auto app = makeApp();
    app->setModel(current);
    app->setModelLoader([](const std::filesystem::path&) {
        return std::shared_ptr<const deskpet::model::Model>{};
    });
    app->loadModelAsync("models/broken.vrm");
    app->waitForModelLoad();
    window_.pollsBeforeQuit = 2;
    (void)app->run();
    EXPECT_EQ(renderer_.lastScene.character.model, current.get());
    EXPECT_TRUE(app->modelPath().empty());
}

TEST_F(ApplicationTest, OpenModelButton_LoadsChosenFile) {
    using Kind = deskpet::ui::SettingsAction::Kind;
    const auto chosen = makeNamedModel("Chosen");
    window_.openFileResult = std::filesystem::path("C:/models/chosen.pmx");
    // 작업 스레드가 끝날 시간을 줌 (가짜 시간은 기다리지 않으므로 실제로 잠깐 쉼)
    window_.onPoll = [](int, deskpet::testing::FakeWindowState&) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    };
    window_.pollsBeforeQuit = 200;
    auto app = makeApp();
    app->setModelLoader([&](const std::filesystem::path&) { return chosen; });
    app->applySettingsAction({Kind::OpenModel, 0, {}, 0, false});  // 설정 창 모델 탭의 "모델 열기"
    (void)app->run();

    EXPECT_EQ(window_.openFileDialogCount, 1);
    EXPECT_EQ(renderer_.lastScene.character.model, chosen.get());
    EXPECT_EQ(app->modelPath(), std::filesystem::path("C:/models/chosen.pmx"));
}

TEST_F(ApplicationTest, OpenModelCancelled_DoesNothing) {
    using Kind = deskpet::ui::SettingsAction::Kind;
    window_.pollsBeforeQuit = 3;
    int loads = 0;
    auto app = makeApp();
    app->setModelLoader([&](const std::filesystem::path&) {
        ++loads;
        return std::shared_ptr<const deskpet::model::Model>{};
    });
    app->applySettingsAction({Kind::OpenModel, 0, {}, 0, false});
    (void)app->run();
    EXPECT_EQ(window_.openFileDialogCount, 1);
    EXPECT_EQ(loads, 0);
}

// ---------------------------------------------------------------------------
// 다른 창 위를 걷기 (M6)
// ---------------------------------------------------------------------------

namespace {

// 발 (1700, 540)에서 떨어뜨림 (DragAndRelease_FallsBackToGround와 같은 입력)
void dropFromAbove(FakeWindowState& window) {
    window.frames.push_back({core::PointerDownEvent{{1780.0f, 1000.0f}, core::MouseButton::Left}});
    window.frames.push_back({core::PointerMoveEvent{{1700.0f, 500.0f}}});
    for (int i = 0; i < 12; ++i) {
        window.frames.push_back({});
    }
    window.frames.push_back({core::PointerUpEvent{{1700.0f, 500.0f}, core::MouseButton::Left}});
    window.pollsBeforeQuit = 180;
}

}  // namespace

TEST_F(ApplicationTest, DroppedAboveWindow_LandsOnItsTopEdge) {
    window_.surfaces = {{1500, 700, 1900, 1000}};
    dropFromAbove(window_);
    auto app = makeApp();
    (void)app->run();
    EXPECT_EQ(app->character().state(), State::Idle);
    EXPECT_FLOAT_EQ(app->character().position().y, 700.0f);
}

TEST_F(ApplicationTest, WindowClosedUnderCharacter_FallsToFloor) {
    window_.surfaces = {{1500, 700, 1900, 1000}};
    dropFromAbove(window_);
    window_.pollsBeforeQuit = 300;
    window_.onPoll = [](int poll, FakeWindowState& w) {
        if (poll == 180) {
            w.surfaces.clear();  // 2초 뒤 창이 닫힘
        }
    };
    auto app = makeApp();
    (void)app->run();
    EXPECT_FLOAT_EQ(app->character().position().y, 1040.0f);
}

TEST_F(ApplicationTest, WalkOnWindowsDisabled_IgnoresWindows) {
    config_.character.walkOnWindows = false;
    window_.surfaces = {{1500, 700, 1900, 1000}};
    dropFromAbove(window_);
    auto app = makeApp();
    (void)app->run();
    EXPECT_FLOAT_EQ(app->character().position().y, 1040.0f);
}

TEST_F(ApplicationTest, SavedPositionAboveWindow_FallsOntoThatWindow) {
    // 저장 위치를 복원할 때 바닥을 먼저 구해야 함. 예전엔 옛 바닥(0)에 발을 붙인 뒤 바닥을
    // 찾아, 화면 맨 위 창 윗변에 서 버렸음
    config_.state.lastX = 1700;
    config_.state.lastY = 300;
    window_.surfaces = {{1000, 0, 1900, 200}, {1500, 700, 1900, 1000}};  // 위쪽 창, 발 아래 창
    window_.pollsBeforeQuit = 120;
    auto app = makeApp();
    (void)app->run();
    EXPECT_EQ(app->character().state(), State::Idle);
    EXPECT_FLOAT_EQ(app->character().position().y, 700.0f);
}

// ---------------------------------------------------------------------------
// 설정 창 (ADR-0016)
// ---------------------------------------------------------------------------

TEST_F(ApplicationTest, SettingsMenu_OpensSettingsWindowAndDrawsItEveryFrame) {
    window_.frames.push_back({core::PointerUpEvent{{1780.0f, 1000.0f}, core::MouseButton::Right}});
    window_.menuChoice = static_cast<int>(MenuCommand::Settings);
    window_.pollsBeforeQuit = 4;
    auto app = makeApp();
    (void)app->run();

    ASSERT_TRUE(app->settingsOpen());
    EXPECT_NE(renderer_.lastScene.ui, nullptr);
    // 열려 있는 동안 장면이 매 프레임 달라 Present를 생략하지 않음
    EXPECT_NE(renderer_.lastScene.uiFrame, renderer_.previousScene.uiFrame);
    const core::RectI settings = app->settingsRect();
    EXPECT_LT(settings.right, app->characterRect().right);  // 캐릭터 옆 (화면 오른쪽 끝이라 왼쪽)
    EXPECT_GE(settings.left, 0);
}

TEST_F(ApplicationTest, PressOnSettingsWindow_GoesToSettingsNotCharacter) {
    // 설정 창 위에서 누르고 끌어도 캐릭터를 끌지 않고, 그 동안 창은 클릭을 받음
    window_.frames.push_back({core::PointerUpEvent{{1780.0f, 1000.0f}, core::MouseButton::Right}});
    window_.menuChoice = static_cast<int>(MenuCommand::Settings);
    window_.pollsBeforeQuit = 8;
    Application* appPtr = nullptr;
    bool clickableOverSettings = false;
    window_.onPoll = [&](int poll, FakeWindowState& state) {
        if (poll < 2 || appPtr == nullptr) {
            return;
        }
        const core::RectI r = appPtr->settingsRect();
        const Vec2 inside{static_cast<float>(r.left + 200), static_cast<float>(r.bottom - 20)};
        state.cursor = {static_cast<int>(inside.x), static_cast<int>(inside.y)};
        if (poll == 4) {
            state.frames.push_back({core::PointerDownEvent{inside, core::MouseButton::Left}});
        } else if (poll == 5) {
            state.frames.push_back({core::PointerMoveEvent{{inside.x - 300.0f, inside.y}}});
            clickableOverSettings = !state.clickThrough;
        } else if (poll == 6) {
            state.frames.push_back({core::PointerUpEvent{inside, core::MouseButton::Left}});
        }
    };
    auto app = makeApp();
    appPtr = app.get();
    (void)app->run();

    EXPECT_TRUE(clickableOverSettings);
    EXPECT_NE(app->character().state(), State::Dragged);
    EXPECT_EQ(boxTopLeft(*app), kStartTopLeft);  // 캐릭터는 그대로
}

TEST_F(ApplicationTest, ClosingSettingsWindow_RestoresClickThrough) {
    // 닫기 버튼으로 닫은 뒤 빈 곳은 다시 클릭 통과 (화면 전체 투명창이 클릭을 막지 않음)
    window_.frames.push_back({core::PointerUpEvent{{1780.0f, 1000.0f}, core::MouseButton::Right}});
    window_.menuChoice = static_cast<int>(MenuCommand::Settings);
    window_.pollsBeforeQuit = 10;
    Application* appPtr = nullptr;
    Vec2 closeButton;
    bool clickThroughAfterClose = false;
    window_.onPoll = [&](int poll, FakeWindowState& state) {
        if (poll < 2 || appPtr == nullptr) {
            return;
        }
        if (poll == 3) {
            const core::RectI r = appPtr->settingsRect();
            closeButton = {static_cast<float>(r.right - 22), static_cast<float>(r.top + 22)};
        }
        if (poll <= 6) {
            state.cursor = {static_cast<int>(closeButton.x), static_cast<int>(closeButton.y)};
        }
        if (poll == 4) {
            state.frames.push_back({core::PointerDownEvent{closeButton, core::MouseButton::Left}});
        } else if (poll == 5) {
            state.frames.push_back({core::PointerUpEvent{closeButton, core::MouseButton::Left}});
        } else if (poll == 8) {
            state.cursor = {100, 100};  // 캐릭터도 설정 창도 없는 곳
        } else if (poll == 9) {
            clickThroughAfterClose = state.clickThrough;
        }
    };
    auto app = makeApp();
    appPtr = app.get();
    (void)app->run();

    EXPECT_FALSE(app->settingsOpen());
    EXPECT_TRUE(clickThroughAfterClose);
}

TEST_F(ApplicationTest, SettingsActions_ApplyAndAreSavedImmediately) {
    using deskpet::ui::SettingsAction;
    using Kind = SettingsAction::Kind;
    config_.animation.idleLoopStart = 1.5f;
    auto app = makeApp();
    std::vector<core::IniValue> written;
    app->setSettingsWriter([&](const std::vector<core::IniValue>& values) {
        written.insert(written.end(), values.begin(), values.end());
    });
    std::vector<std::string> loaded;
    float loadedLoopStart = 0.0f;
    app->setClipLoader([&](deskpet::anim::Motion motion, const std::string& configured,
                           float loopStart) -> std::shared_ptr<const deskpet::model::MotionClip> {
        EXPECT_EQ(motion, deskpet::anim::Motion::Idle);
        loaded.push_back(configured);
        loadedLoopStart = loopStart;
        return nullptr;
    });

    app->applySettingsAction({Kind::SetClip, 0, "models/pet.glb#Idle", 0, false});
    app->applySettingsAction({Kind::SetScale, 0, {}, 150, false});
    app->applySettingsAction({Kind::SetLookAt, 0, {}, 0, false});
    app->applySettingsAction({Kind::SetWalkOnWindows, 0, {}, 0, false});
    app->applySettingsAction({Kind::SetIdleMotion, 0, {}, 0, true});

    EXPECT_EQ(loaded, (std::vector<std::string>{"models/pet.glb#Idle"}));
    EXPECT_FLOAT_EQ(loadedLoopStart, 1.5f);  // 설정의 반복 시작 시각을 그대로
    EXPECT_EQ(app->scalePercent(), 150);
    const auto has = [&](const char* section, const char* key, const char* value) {
        return std::ranges::any_of(written, [&](const core::IniValue& v) {
            return v.section == section && v.key == key && v.value == value;
        });
    };
    EXPECT_TRUE(has("animation", "idle_clip", "models/pet.glb#Idle"));
    EXPECT_TRUE(has("state", "scale", "150"));
    EXPECT_TRUE(has("animation", "look_at", "false"));
    EXPECT_TRUE(has("character", "walk_on_windows", "false"));
    EXPECT_TRUE(has("animation", "idle_motion", "true"));
}

namespace {

// 설정 창 동작을 적용하고 쓴 값을 모음
struct SettingsHarness {
    std::vector<core::IniValue> written;
    bool has(const char* section, const char* key, const char* value) const {
        return std::ranges::any_of(written, [&](const core::IniValue& v) {
            return v.section == section && v.key == key && v.value == value;
        });
    }
    void attach(Application& app) {
        app.setSettingsWriter([this](const std::vector<core::IniValue>& values) {
            written.insert(written.end(), values.begin(), values.end());
        });
    }
};

}  // namespace

TEST_F(ApplicationTest, GraphicsSettings_AreAppliedToRendererAndSaved) {
    using Kind = deskpet::ui::SettingsAction::Kind;
    auto app = makeApp();
    SettingsHarness h;
    h.attach(*app);
    app->applySettingsAction({Kind::SetVsync, 0, {}, 0, false});
    app->applySettingsAction({Kind::SetMsaa, 0, {}, 8, false});
    app->applySettingsAction({Kind::SetMsaa, 0, {}, 3, false});  // 지원하지 않는 값은 무시
    app->applySettingsAction(
        {Kind::SetOutline, 0, {}, static_cast<int>(deskpet::core::OutlineMode::Off), false});

    EXPECT_FALSE(renderer_.options.vsync);
    EXPECT_EQ(renderer_.options.msaaSamples, 8);
    EXPECT_EQ(renderer_.options.outline, deskpet::core::OutlineMode::Off);
    EXPECT_EQ(renderer_.setOptionsCount, 3);
    EXPECT_TRUE(h.has("renderer", "vsync", "false"));
    EXPECT_TRUE(h.has("renderer", "msaa", "8"));
    EXPECT_FALSE(h.has("renderer", "msaa", "3"));
    EXPECT_TRUE(h.has("renderer", "outline", "off"));

    // 외곽선 두께 (%): 모델이 정한 굵기에 곱하는 배율. 0 ~ 300으로 제한
    app->applySettingsAction({Kind::SetOutlineScale, 0, {}, 150, false});
    EXPECT_FLOAT_EQ(renderer_.options.outlineScale, 1.5f);
    EXPECT_TRUE(h.has("renderer", "outline_scale", "150"));
    app->applySettingsAction({Kind::SetOutlineScale, 0, {}, 900, false});
    EXPECT_FLOAT_EQ(renderer_.options.outlineScale, 3.0f);
}

TEST_F(ApplicationTest, TexturePaddingSetting_ReloadsModelAndSaves) {
    // 여백 채우기는 텍스처를 준비할 때 하므로 바꾸면 로더에 알리고 지금 모델을 다시 읽음
    using Kind = deskpet::ui::SettingsAction::Kind;
    const auto model = std::make_shared<deskpet::model::Model>(deskpet::test::makeSkeletonModel());
    std::vector<std::filesystem::path> loads;
    std::vector<deskpet::core::TexturePadding> handled;
    window_.pollsBeforeQuit = 3;
    auto app = makeApp();
    SettingsHarness h;
    h.attach(*app);
    app->setModelLoader([&](const std::filesystem::path& path) {
        loads.push_back(path);
        return std::shared_ptr<const deskpet::model::Model>(model);
    });
    app->setTexturePaddingHandler(
        [&](deskpet::core::TexturePadding padding) { handled.push_back(padding); });
    app->loadModelAsync("C:/models/pet.glb");
    app->waitForModelLoad();
    (void)app->run();  // 읽은 모델 반영
    ASSERT_EQ(app->modelPath(), std::filesystem::path("C:/models/pet.glb"));

    app->applySettingsAction({Kind::SetTexturePadding,
                              0,
                              {},
                              static_cast<int>(deskpet::core::TexturePadding::Off),
                              false});
    app->applySettingsAction(  // 같은 값이면 다시 읽지 않음
        {Kind::SetTexturePadding,
         0,
         {},
         static_cast<int>(deskpet::core::TexturePadding::Off),
         false});
    app->waitForModelLoad();

    EXPECT_EQ(handled,
              (std::vector<deskpet::core::TexturePadding>{deskpet::core::TexturePadding::Off}));
    EXPECT_EQ(loads.size(), 2U);
    EXPECT_TRUE(h.has("renderer", "texture_padding", "off"));
}

TEST_F(ApplicationTest, TexturePaddingSetting_RetexturesWithoutReloadingFile) {
    // 텍스처 처리기가 있으면 파일을 다시 읽지 않고(파싱·클립·자세 경계 상자 생략) 지금 모델을
    // 복사해 텍스처만 다시 준비. 처리기가 실패하면(원본 픽셀이 없는 텍스처 등) 파일을 다시 읽음
    using Kind = deskpet::ui::SettingsAction::Kind;
    using deskpet::core::TexturePadding;
    const auto model = std::make_shared<deskpet::model::Model>(deskpet::test::makeSkeletonModel());
    int loads = 0;
    std::vector<TexturePadding> processed;
    bool processorSucceeds = true;
    const deskpet::model::Model* afterRetexture = nullptr;
    int loadsAfterRetexture = 0;
    Application* appPtr = nullptr;
    window_.onPoll = [&](int poll, FakeWindowState&) {
        if (appPtr == nullptr) {
            return;
        }
        if (poll == 2) {
            appPtr->applySettingsAction(
                {Kind::SetTexturePadding, 0, {}, static_cast<int>(TexturePadding::Off), false});
            appPtr->waitForModelLoad();
        } else if (poll == 4) {
            afterRetexture = renderer_.lastScene.character.model;
            loadsAfterRetexture = loads;
            processorSucceeds = false;
            appPtr->applySettingsAction(
                {Kind::SetTexturePadding, 0, {}, static_cast<int>(TexturePadding::On), false});
            appPtr->waitForModelLoad();
        }
    };
    window_.pollsBeforeQuit = 6;
    auto app = makeApp();
    appPtr = app.get();
    app->setModelLoader([&](const std::filesystem::path&) {
        ++loads;
        return std::shared_ptr<const deskpet::model::Model>(model);
    });
    app->setTextureProcessor([&](deskpet::model::Model&, TexturePadding padding) {
        processed.push_back(padding);
        return processorSucceeds;
    });
    app->loadModelAsync("C:/models/pet.glb");
    app->waitForModelLoad();
    (void)app->run();

    EXPECT_EQ(loadsAfterRetexture, 1);  // 파일을 다시 읽지 않음
    ASSERT_NE(afterRetexture, nullptr);
    EXPECT_NE(afterRetexture, model.get());  // 텍스처를 바꾼 복사본
    EXPECT_EQ(processed, (std::vector<TexturePadding>{TexturePadding::Off, TexturePadding::On}));
    EXPECT_EQ(loads, 2);  // 처리기가 실패하면 파일을 다시 읽음
    EXPECT_EQ(app->modelPath(), std::filesystem::path("C:/models/pet.glb"));
}

TEST_F(ApplicationTest, ThemeSetting_FollowsSystemUnlessChosen) {
    using Kind = deskpet::ui::SettingsAction::Kind;
    using deskpet::core::UiTheme;
    auto app = makeApp();
    SettingsHarness h;
    h.attach(*app);
    app->setUiDarkTheme(true);  // Windows 앱 모드: 어둡게
    EXPECT_TRUE(app->uiDarkTheme());

    app->applySettingsAction({Kind::SetTheme, 0, {}, static_cast<int>(UiTheme::Light), false});
    EXPECT_FALSE(app->uiDarkTheme());
    EXPECT_TRUE(h.has("ui", "theme", "light"));

    app->setUiDarkTheme(false);
    app->applySettingsAction({Kind::SetTheme, 0, {}, static_cast<int>(UiTheme::Dark), false});
    EXPECT_TRUE(app->uiDarkTheme());
    EXPECT_TRUE(h.has("ui", "theme", "dark"));

    app->applySettingsAction({Kind::SetTheme, 0, {}, static_cast<int>(UiTheme::System), false});
    EXPECT_FALSE(app->uiDarkTheme());
    EXPECT_TRUE(h.has("ui", "theme", "system"));

    app->applySettingsAction({Kind::SetTheme, 0, {}, 7, false});  // 범위 밖은 무시
    EXPECT_FALSE(app->uiDarkTheme());
}

TEST_F(ApplicationTest, WindowAndMovementSettings_AreAppliedAndSaved) {
    using Kind = deskpet::ui::SettingsAction::Kind;
    auto app = makeApp();
    SettingsHarness h;
    h.attach(*app);
    app->applySettingsAction({Kind::SetAlwaysOnTop, 0, {}, 0, false});
    app->applySettingsAction({Kind::SetWalk, 0, {}, 0, false});
    app->applySettingsAction({Kind::SetGravity, 0, {}, 1200, false});
    app->applySettingsAction({Kind::SetDragThreshold, 0, {}, 10, false});

    EXPECT_EQ(window_.alwaysOnTop, std::optional<bool>(false));
    const auto& params = app->character().params();
    EXPECT_FLOAT_EQ(params.walkSpeed, 0.0f);  // 걷기 끔
    EXPECT_FLOAT_EQ(params.gravity, 1200.0f);
    EXPECT_FLOAT_EQ(params.dragThreshold, 10.0f);
    EXPECT_TRUE(h.has("window", "always_on_top", "false"));
    EXPECT_TRUE(h.has("character", "walk", "false"));
    EXPECT_TRUE(h.has("character", "gravity", "1200"));

    app->applySettingsAction({Kind::SetWalk, 0, {}, 0, true});
    app->applySettingsAction({Kind::SetWalkSpeed, 0, {}, 90, false});
    EXPECT_FLOAT_EQ(app->character().params().walkSpeed, 90.0f);
    app->applySettingsAction({Kind::ResetMovement, 0, {}, 0, false});
    const deskpet::core::CharacterConfig defaults;
    EXPECT_FLOAT_EQ(app->character().params().gravity, defaults.gravity);
    EXPECT_FLOAT_EQ(app->character().params().walkSpeed, defaults.walkSpeed);
    EXPECT_TRUE(h.has("character", "walk_speed", "60"));
}

TEST_F(ApplicationTest, InteractClipSetting_IsSavedWithoutLoopStart) {
    using Kind = deskpet::ui::SettingsAction::Kind;
    auto app = makeApp();
    SettingsHarness h;
    h.attach(*app);
    float loopStart = -1.0f;
    app->setClipLoader([&](deskpet::anim::Motion motion, const std::string&,
                           float start) -> std::shared_ptr<const deskpet::model::MotionClip> {
        EXPECT_EQ(motion, deskpet::anim::Motion::Interact);
        loopStart = start;
        return nullptr;
    });
    app->applySettingsAction({Kind::SetClip, 4, "models/pet.glb#Wave", 0, false});
    EXPECT_TRUE(h.has("animation", "interact_clip", "models/pet.glb#Wave"));
    EXPECT_FLOAT_EQ(loopStart, 0.0f);  // 한 번만 재생하므로 반복 시작 없음
}

TEST_F(ApplicationTest, LoopStartSetting_IsSavedAndUsedForNextClip) {
    using Kind = deskpet::ui::SettingsAction::Kind;
    auto app = makeApp();
    SettingsHarness h;
    h.attach(*app);
    float loopStart = -1.0f;
    app->setClipLoader([&](deskpet::anim::Motion, const std::string&,
                           float start) -> std::shared_ptr<const deskpet::model::MotionClip> {
        loopStart = start;
        auto clip = std::make_shared<deskpet::model::MotionClip>();
        clip->frameCount = 31;  // 1초
        clip->loopStart = start;
        return clip;
    });
    app->applySettingsAction({Kind::SetClip, 1, "models/pet.glb#Walk", 0, false});
    deskpet::ui::SettingsAction loop{Kind::SetLoopStart, 1, {}, 0, false};
    loop.value = 0.5f;
    app->applySettingsAction(loop);
    EXPECT_TRUE(h.has("animation", "walk_loop_start", "0.5"));
    // 다른 클립으로 바꿔도 같은 반복 시작 시각으로 읽음
    app->applySettingsAction({Kind::SetClip, 1, "models/pet.glb#Run", 0, false});
    EXPECT_FLOAT_EQ(loopStart, 0.5f);
}

TEST_F(ApplicationTest, ClearingClip_ReturnsToCodeMotionWithoutLoading) {
    using Kind = deskpet::ui::SettingsAction::Kind;
    config_.animation.walkClip = "walk.vrma";
    auto app = makeApp();
    int loads = 0;
    app->setClipLoader([&](deskpet::anim::Motion, const std::string&, float) {
        ++loads;
        return std::shared_ptr<const deskpet::model::MotionClip>{};
    });
    std::vector<core::IniValue> written;
    app->setSettingsWriter([&](const std::vector<core::IniValue>& values) { written = values; });

    app->applySettingsAction({Kind::SetClip, 1, "", 0, false});  // 걷기 → 기본 동작
    EXPECT_EQ(loads, 0);
    ASSERT_EQ(written.size(), 1U);
    EXPECT_EQ(written[0].key, "walk_clip");
    EXPECT_EQ(written[0].value, "");
}
