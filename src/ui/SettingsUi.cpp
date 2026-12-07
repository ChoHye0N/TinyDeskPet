#include "ui/SettingsUi.h"

#include "ui/Icons.h"
#include "ui/Theme.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <imgui.h>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace deskpet::ui {
namespace {

// 크기는 96 DPI 기준 px (scale_을 곱해 씀)
constexpr float kWindowWidth = 560.0f;
constexpr float kWindowHeight = 420.0f;
constexpr float kTitleHeight = 44.0f;
constexpr float kNavWidth = 132.0f;  // 밝은 테마: 왼쪽 세로 탭
constexpr float kNavTabHeight = 34.0f;
constexpr float kTopTabHeight = 36.0f;  // 어두운 테마: 제목 아래 가로 탭
constexpr float kTopTabWidth = 64.0f;
constexpr float kTopTabLeft = 10.0f;
constexpr float kLabelWidth = 72.0f;  // 모델 탭의 "이름 | 값" 이름 열
constexpr float kIconSize = 16.0f;
constexpr float kPetGap = 24.0f;       // 캐릭터와 창 사이
constexpr float kScreenMargin = 8.0f;  // 화면 가장자리와 창 사이
constexpr float kToggleWidth = 36.0f;
constexpr float kToggleHeight = 20.0f;
constexpr float kSegmentHeight = 28.0f;
constexpr float kSliderHeight = 22.0f;
constexpr float kValueWidth = 52.0f;  // 슬라이더 오른쪽 값 글자 칸

struct TabInfo {
    SettingsTab tab;
    Icon icon;
    const char* label;
};
constexpr std::array<TabInfo, 6> kTabs = {{
    {SettingsTab::Model, Icon::User, "모델"},
    {SettingsTab::Motion, Icon::Play, "동작"},
    {SettingsTab::Display, Icon::Monitor, "화면"},
    {SettingsTab::Graphics, Icon::Image, "그래픽"},
    {SettingsTab::Advanced, Icon::Sliders, "고급"},
    {SettingsTab::About, Icon::Info, "정보"},
}};

ImVec2 offset(ImVec2 a, float x, float y) {
    return {a.x + x, a.y + y};
}

// 내용 탭을 그리는 동안의 배치 상태
struct Layout {
    const Palette& p;
    float s;  // DPI 배율
    // 밝은 테마: 묶음마다 흰 카드. 어두운 테마: 바탕 없이 줄 사이 선만
    bool cards;
    // 이 탭에서 시작한 묶음 수
    int sections = 0;
    // 지금 묶음의 첫 줄 (위에 선을 긋지 않음)
    bool firstRow = true;
};

void gap(float height) {
    ImGui::Dummy({0.0f, height});
}

void divider(const Layout& ui) {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(pos, offset(pos, ImGui::GetContentRegionAvail().x, 0.0f),
                                        ui.p.divider, ui.s);
}

// 설정 묶음 시작. 높이는 내용에 맞춰짐. 안에서는 줄 간격을 0으로 두고 줄이 직접 여백을 넣음
void beginSection(const char* id, Layout& ui) {
    const float s = ui.s;
    if (!ui.cards && ui.sections > 0) {
        divider(ui);
    }
    ++ui.sections;
    ui.firstRow = true;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8.0f * s, 0.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        ui.cards ? ImVec2{12.0f * s, 2.0f * s} : ImVec2{0.0f, 0.0f});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui.cards ? ui.p.card : IM_COL32(0, 0, 0, 0));
    ImGuiChildFlags flags = ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding;
    if (ui.cards) {
        flags |= ImGuiChildFlags_Borders;
    }
    ImGui::BeginChild(id, {0.0f, 0.0f}, flags,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void endSection(const Layout& ui) {
    ImGui::EndChild();
    ImGui::PopStyleVar();
    if (ui.cards) {
        gap(8.0f * ui.s);
    }
}

// 줄 위: 둘째 줄부터 구분선, 그리고 위 여백
void rowTop(Layout& ui) {
    if (!ui.firstRow) {
        divider(ui);
    }
    ui.firstRow = false;
    gap(10.0f * ui.s);
}

void rowBottom(const Layout& ui) {
    gap(10.0f * ui.s);
}

struct Row {
    float left;
    float bottom;
};

// 한 줄: 왼쪽에 이름(+ 작은 설명, 줄바꿈), 오른쪽 끝에 control 크기의 위젯 자리. 이름과 위젯은
// 세로 가운데를 맞춤. 돌아오면 커서가 위젯 자리에 있음 → 위젯을 그린 뒤 endRow
Row beginRow(Layout& ui, const char* label, const char* sub, ImVec2 control) {
    const float s = ui.s;
    rowTop(ui);
    const float left = ImGui::GetCursorPosX();
    const float top = ImGui::GetCursorPosY();
    const float avail = ImGui::GetContentRegionAvail().x;
    const float textWidth = std::max(avail - control.x - 12.0f * s, 40.0f * s);
    const float labelHeight = ImGui::GetFontSize();
    float subHeight = 0.0f;
    if (sub != nullptr) {
        ImGui::PushFont(nullptr, kSmallFontSize);
        subHeight = ImGui::CalcTextSize(sub, nullptr, false, textWidth).y + 2.0f * s;
        ImGui::PopFont();
    }
    const float textHeight = labelHeight + subHeight;
    const float height = std::max(textHeight, control.y);
    const float textTop = top + (height - textHeight) * 0.5f;
    ImGui::SetCursorPos({left, textTop});
    ImGui::TextUnformatted(label);
    if (sub != nullptr) {
        ImGui::SetCursorPos({left, textTop + labelHeight + 2.0f * s});
        ImGui::PushFont(nullptr, kSmallFontSize);
        ImGui::PushTextWrapPos(left + textWidth);
        ImGui::TextDisabled("%s", sub);
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
    }
    ImGui::SetCursorPos({left + avail - control.x, top + (height - control.y) * 0.5f});
    return {left, top + height};
}

void endRow(const Layout& ui, Row row) {
    ImGui::SetCursorPos({row.left, row.bottom});
    rowBottom(ui);
}

// 작은 보조 글자 (줄바꿈)
void smallText(const char* text) {
    ImGui::PushFont(nullptr, kSmallFontSize);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", text);
    ImGui::PopTextWrapPos();
    ImGui::PopFont();
}

void infoRow(const char* label, const std::string& value, float scale) {
    if (value.empty()) {
        return;
    }
    gap(6.0f * scale);
    const float left = ImGui::GetCursorPosX();
    ImGui::TextDisabled("%s", label);
    ImGui::SameLine(left + kLabelWidth * scale);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(value.c_str());
    ImGui::PopTextWrapPos();
}

// 켜기/끄기 스위치 (ImGui 체크박스 대신). 눌리면 true
bool toggle(const char* id, bool on, const Layout& ui) {
    const Palette& p = ui.p;
    const ImVec2 size{kToggleWidth * ui.s, kToggleHeight * ui.s};
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id, size);
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const float radius = size.y * 0.5f;
    list.AddRectFilled(pos, offset(pos, size.x, size.y), on ? p.accent : p.toggleOff, radius);
    const float knobX = on ? pos.x + size.x - radius : pos.x + radius;
    list.AddCircleFilled({knobX, pos.y + radius}, radius - 3.0f * ui.s, on ? p.knob : p.knobOff);
    return clicked;
}

// 이름(+설명) 왼쪽, 스위치 오른쪽 끝. 눌리면 true
bool toggleRow(Layout& ui, const char* label, const char* sub, const char* id, bool on) {
    const Row row = beginRow(ui, label, sub, {kToggleWidth * ui.s, kToggleHeight * ui.s});
    const bool clicked = toggle(id, on, ui);
    endRow(ui, row);
    return clicked;
}

// 얇은 트랙 + 둥근 손잡이 슬라이더 (step 단위로 맞춤)와 그 오른쪽의 값 글자. width는 둘을 합친
// 폭. 값이 바뀌면 새 값
std::optional<float> slider(const char* id, float value, float min, float max, float step,
                            const std::string& valueText, float width, const Layout& ui,
                            bool enabled = true) {
    const Palette& p = ui.p;
    const float s = ui.s;
    const float height = kSliderHeight * s;
    const float knob = 7.0f * s;
    const float trackWidth = width - kValueWidth * s;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, {trackWidth, height});
    const float left = pos.x + knob;
    const float right = pos.x + trackWidth - knob;
    std::optional<float> changed;
    if (ImGui::IsItemActive() && right > left && max > min && step > 0.0f) {
        const float t = std::clamp((ImGui::GetIO().MousePos.x - left) / (right - left), 0.0f, 1.0f);
        const float steps = std::round(t * (max - min) / step);
        const float picked = std::clamp(min + steps * step, min, max);
        if (std::abs(picked - value) > step * 0.01f) {
            changed = picked;
            value = picked;
        }
    }
    const float t = max > min ? std::clamp((value - min) / (max - min), 0.0f, 1.0f) : 0.0f;
    const float x = left + t * (right - left);
    const float y = pos.y + height * 0.5f;
    const float track = 2.0f * s;
    ImDrawList& list = *ImGui::GetWindowDrawList();
    list.AddRectFilled({left, y - track}, {right, y + track}, p.frameHover, track);
    list.AddRectFilled({left, y - track}, {x, y + track}, enabled ? p.accent : p.toggleOff, track);
    list.AddCircleFilled({x, y}, knob, enabled ? p.sliderKnob : p.toggleOff);
    const ImVec2 text = ImGui::CalcTextSize(valueText.c_str());
    list.AddText({pos.x + width - text.x, y - text.y * 0.5f}, p.textSecondary, valueText.c_str());
    return changed;
}

// "이름(+설명) | 슬라이더 값" 한 줄. 값이 바뀌면 새 값 (값 글자는 다음 프레임부터 새 값)
std::optional<int> sliderRow(Layout& ui, const char* label, const char* sub, const char* id,
                             int value, int min, int max, int step, const char* unit = "",
                             bool enabled = true) {
    const float width = std::min(230.0f * ui.s, ImGui::GetContentRegionAvail().x * 0.58f);
    const Row row = beginRow(ui, label, sub, {width, kSliderHeight * ui.s});
    const std::optional<float> picked =
        slider(id, static_cast<float>(value), static_cast<float>(min), static_cast<float>(max),
               static_cast<float>(step), std::to_string(value) + unit, width, ui, enabled);
    endRow(ui, row);
    if (picked) {
        return static_cast<int>(std::lround(*picked));
    }
    return std::nullopt;
}

// 선택 버튼 묶음의 폭: 가장 긴 글자에 맞춘 같은 폭 N칸
template <std::size_t N>
float segmentedWidth(const std::array<const char*, N>& labels, float scale) {
    float widest = 0.0f;
    for (const char* label : labels) {
        widest = std::max(widest, ImGui::CalcTextSize(label).x);
    }
    return (widest + 20.0f * scale) * static_cast<float>(N);
}

// 붙어 있는 선택 버튼들 (하나만 선택). 다른 것을 누르면 그 번호
template <std::size_t N>
std::optional<std::size_t> segmented(const char* id, const std::array<const char*, N>& labels,
                                     std::size_t selected, float totalWidth, const Layout& ui) {
    const Palette& p = ui.p;
    const float s = ui.s;
    std::optional<std::size_t> picked;
    const float width = totalWidth / static_cast<float>(N);
    const float height = kSegmentHeight * s;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImDrawList& list = *ImGui::GetWindowDrawList();
    list.AddRectFilled(start, offset(start, totalWidth, height), p.frame, 8.0f * s);
    ImGui::PushID(id);
    for (std::size_t i = 0; i < N; ++i) {
        const ImVec2 pos = offset(start, width * static_cast<float>(i), 0.0f);
        ImGui::SetCursorScreenPos(pos);
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::InvisibleButton("##seg", {width, height}) && i != selected) {
            picked = i;
        }
        ImGui::PopID();
        const bool on = i == selected;
        const bool hovered = ImGui::IsItemHovered();
        if (on || hovered) {
            const float inset = 2.0f * s;
            list.AddRectFilled(offset(pos, inset, inset),
                               offset(pos, width - inset, height - inset),
                               on ? p.selected : p.frameHover, 6.0f * s);
        }
        const ImVec2 text = ImGui::CalcTextSize(labels[i]);
        list.AddText(offset(pos, (width - text.x) * 0.5f, (height - text.y) * 0.5f),
                     on || hovered ? p.text : p.textSecondary, labels[i]);
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(offset(start, 0.0f, height));
    gap(0.0f);
    return picked;
}

// "이름(+설명) | 선택 버튼 묶음" 한 줄
template <std::size_t N>
std::optional<std::size_t> segmentedRow(Layout& ui, const char* label, const char* sub,
                                        const char* id, const std::array<const char*, N>& labels,
                                        std::size_t selected) {
    const float width = segmentedWidth(labels, ui.s);
    const Row row = beginRow(ui, label, sub, {width, kSegmentHeight * ui.s});
    const std::optional<std::size_t> picked = segmented(id, labels, selected, width, ui);
    endRow(ui, row);
    return picked;
}

constexpr float kButtonIconSpace = kIconSize + 8.0f;

ImVec2 iconButtonSize(const char* label, float scale) {
    const ImVec2 padding = ImGui::GetStyle().FramePadding;
    const ImVec2 text = ImGui::CalcTextSize(label, nullptr, true);
    return {text.x + (padding.x + kButtonIconSpace * scale) * 2.0f, ImGui::GetFrameHeight()};
}

// 왼쪽에 아이콘이 있는 버튼
bool iconButton(const char* label, Icon icon, const Palette& p, float scale) {
    const ImVec2 padding = ImGui::GetStyle().FramePadding;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        {padding.x + kButtonIconSpace * scale, padding.y});
    const bool clicked = ImGui::Button(label);
    ImGui::PopStyleVar();
    const ImVec2 itemMin = ImGui::GetItemRectMin();
    const ImVec2 itemMax = ImGui::GetItemRectMax();
    drawIcon(*ImGui::GetWindowDrawList(), icon,
             {itemMin.x + padding.x + kIconSize * scale * 0.5f, (itemMin.y + itemMax.y) * 0.5f},
             kIconSize * scale, p.text);
    return clicked;
}

}  // namespace

SettingsUi::SettingsUi() : context_(ImGui::CreateContext()) {
    ImGui::SetCurrentContext(context_);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;  // 창 위치를 imgui.ini에 저장하지 않음 (열 때마다 캐릭터 옆에)
    io.LogFilename = nullptr;
    // 렌더러 백엔드가 텍스처(글꼴 아틀라스)를 만들고 고친다고 표시. 실제 백엔드(D3D11)는 초기화할
    // 때 같은 값을 다시 씀. 백엔드가 없으면(테스트) 텍스처 요청이 처리되지 않고 남을 뿐
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
}

SettingsUi::~SettingsUi() {
    ImGui::DestroyContext(context_);
}

void SettingsUi::setFont(const std::filesystem::path& file) {
    std::error_code ec;
    if (file.empty() || !std::filesystem::is_regular_file(file, ec)) {
        return;  // ImGui는 없는 파일에서 단언(assert)하므로 먼저 확인
    }
    ImGui::SetCurrentContext(context_);
    const std::u8string path = file.u8string();  // ImGui는 UTF-8 경로를 받음
    ImGui::GetIO().Fonts->AddFontFromFileTTF(std::string(path.begin(), path.end()).c_str(),
                                             kFontSize);
}

void SettingsUi::setDarkTheme(bool dark) {
    dark_ = dark;
    styleDirty_ = true;
}

void SettingsUi::setScale(float scale) {
    scale_ = scale > 0.0f ? scale : 1.0f;
    styleDirty_ = true;
}

void SettingsUi::open(core::RectI avoid) {
    ImGui::SetCurrentContext(context_);
    ImGuiIO& io = ImGui::GetIO();
    io.ClearEventsQueue();  // 닫혀 있던 동안의 입력은 버림
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    open_ = true;
    placeWindow_ = true;
    avoid_ = avoid;
}

void SettingsUi::setMousePosition(core::Vec2 position) {
    if (open_) {
        ImGui::SetCurrentContext(context_);
        ImGui::GetIO().AddMousePosEvent(position.x, position.y);
    }
}

void SettingsUi::setMouseButton(bool leftDown) {
    if (open_) {
        ImGui::SetCurrentContext(context_);
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, leftDown);
    }
}

void SettingsUi::addMouseWheel(float notches) {
    if (open_) {
        ImGui::SetCurrentContext(context_);
        ImGui::GetIO().AddMouseWheelEvent(0.0f, notches);
    }
}

void SettingsUi::applyStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    applyTheme(style, dark_);
    style.ScaleAllSizes(scale_);
    style.FontScaleDpi = scale_;
    styleDirty_ = false;
}

ImDrawData* SettingsUi::frame(float dt, core::SizeI display, const SettingsState& state,
                              std::vector<SettingsAction>& actions) {
    if (!open_ || display.width <= 0 || display.height <= 0) {
        wantsMouse_ = false;
        return nullptr;
    }
    ImGui::SetCurrentContext(context_);
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = {static_cast<float>(display.width), static_cast<float>(display.height)};
    io.DeltaTime = dt > 0.0f ? dt : 1.0f / 60.0f;
    if (styleDirty_) {
        applyStyle();
    }
    ImGui::NewFrame();

    const ImVec2 size{kWindowWidth * scale_, kWindowHeight * scale_};
    if (placeWindow_) {
        // 캐릭터 왼쪽에, 자리가 없으면 오른쪽에. 세로는 캐릭터 가운데. 화면 밖으로 나가지 않게
        const float margin = kScreenMargin * scale_;
        const float petGap = kPetGap * scale_;
        float x = static_cast<float>(avoid_.left) - petGap - size.x;
        if (x < margin) {
            x = static_cast<float>(avoid_.right) + petGap;
        }
        x = std::clamp(x, margin, std::max(margin, io.DisplaySize.x - size.x - margin));
        const float y =
            std::clamp(static_cast<float>(avoid_.top + avoid_.bottom) * 0.5f - size.y * 0.5f,
                       margin, std::max(margin, io.DisplaySize.y - size.y - margin));
        ImGui::SetNextWindowPos({x, y}, ImGuiCond_Always);
        placeWindow_ = false;
    }
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);

    bool keepOpen = true;
    constexpr ImGuiWindowFlags kFlags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.0f, 0.0f});
    const bool visible = ImGui::Begin("##settings", nullptr, kFlags);
    ImGui::PopStyleVar();
    if (visible) {
        const float s = scale_;
        const ImVec2 origin = ImGui::GetWindowPos();
        drawTitle(keepOpen);
        float top = kTitleHeight * s;
        if (dark_) {
            // 어두운 테마: 제목 아래 가로 탭, 내용은 창 폭 전체
            drawTopTabs();
            top += kTopTabHeight * s;
            ImGui::SetCursorPos({0.0f, top});
        } else {
            // 밝은 테마: 왼쪽 세로 탭, 오른쪽에 카드
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8.0f * s, 10.0f * s});
            ImGui::BeginChild("##tabs", {kNavWidth * s, ImGui::GetWindowHeight() - top},
                              ImGuiChildFlags_AlwaysUseWindowPadding);
            drawNavTabs();
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::SameLine(0.0f, 0.0f);
        }

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                            dark_ ? ImVec2{16.0f * s, 4.0f * s} : ImVec2{12.0f * s, 4.0f * s});
        ImGui::BeginChild("##content", {0.0f, ImGui::GetWindowHeight() - top},
                          ImGuiChildFlags_AlwaysUseWindowPadding);
        if (!dark_) {
            // 카드 위에 지금 탭 이름
            const auto info = std::ranges::find(kTabs, tab_, &TabInfo::tab);
            ImGui::PushFont(nullptr, kTitleFontSize);
            ImGui::TextUnformatted(info != kTabs.end() ? info->label : "");
            ImGui::PopFont();
        }
        switch (tab_) {
            case SettingsTab::Model: drawModelTab(state, actions); break;
            case SettingsTab::Motion: drawMotionTab(state, actions); break;
            case SettingsTab::Display: drawDisplayTab(state, actions); break;
            case SettingsTab::Graphics: drawGraphicsTab(state, actions); break;
            case SettingsTab::Advanced: drawAdvancedTab(state, actions); break;
            case SettingsTab::About: drawAboutTab(state); break;
        }
        gap(8.0f * s);
        ImGui::EndChild();
        ImGui::PopStyleVar();

        const ImVec2 windowSize = ImGui::GetWindowSize();
        windowRect_ = {static_cast<int>(origin.x), static_cast<int>(origin.y),
                       static_cast<int>(origin.x + windowSize.x),
                       static_cast<int>(origin.y + windowSize.y)};
    }
    ImGui::End();
    ImGui::Render();

    // 닫는 프레임은 커서가 닫기 버튼 위라 WantCaptureMouse가 참. 닫힌 뒤에는 frame()이 다시
    // 계산하지 않으므로 그대로 두면 클릭 통과가 계속 꺼져 화면 전체가 클릭을 받음
    wantsMouse_ = keepOpen && io.WantCaptureMouse;
    if (!keepOpen) {
        open_ = false;
    }
    return ImGui::GetDrawData();
}

// 제목 줄: 발바닥 아이콘, 제목, 닫기. 제목 줄을 끌면 창이 움직임 (창은 NoMove라 직접 옮김)
void SettingsUi::drawTitle(bool& keepOpen) const {
    const Palette& p = palette(dark_);
    const float s = scale_;
    const float height = kTitleHeight * s;
    const ImVec2 origin = ImGui::GetWindowPos();
    const float width = ImGui::GetWindowWidth();
    ImDrawList& list = *ImGui::GetWindowDrawList();

    ImGui::SetCursorPos({0.0f, 0.0f});
    ImGui::InvisibleButton("##drag", {width - height, height});
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
        const ImVec2 delta = ImGui::GetIO().MouseDelta;
        ImGui::SetWindowPos(offset(origin, delta.x, delta.y));
    }
    drawIcon(list, Icon::Paw, offset(origin, 24.0f * s, height * 0.5f), 18.0f * s, p.accent);
    list.AddText(offset(origin, 42.0f * s, (height - ImGui::GetFontSize()) * 0.5f), p.text,
                 "TinyDeskPet 설정");

    ImGui::SetCursorPos({width - height, 0.0f});
    if (ImGui::InvisibleButton("##close", {height, height})) {
        keepOpen = false;
    }
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 center = offset(origin, width - height * 0.5f, height * 0.5f);
    if (hovered) {
        list.AddCircleFilled(center, 13.0f * s, p.frameHover);
    }
    drawIcon(list, Icon::Close, center, kIconSize * s, hovered ? p.text : p.textSecondary);
    ImGui::SetCursorPos({0.0f, height});
}

// 밝은 테마의 왼쪽 세로 탭: 아이콘 + 글자. 선택된 탭은 흰 바탕과 왼쪽 강조색 막대
void SettingsUi::drawNavTabs() {
    const Palette& p = palette(dark_);
    const float s = scale_;
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = kNavTabHeight * s;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0.0f, 4.0f * s});
    for (const TabInfo& info : kTabs) {
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::PushID(static_cast<int>(info.tab));
        if (ImGui::InvisibleButton("##tab", {width, height})) {
            tab_ = info.tab;
        }
        ImGui::PopID();
        const bool selected = tab_ == info.tab;
        if (selected || ImGui::IsItemHovered()) {
            list.AddRectFilled(pos, offset(pos, width, height),
                               selected ? p.selected : p.frameHover, 8.0f * s);
        }
        if (selected) {
            list.AddRectFilled(offset(pos, 0.0f, 9.0f * s),
                               offset(pos, 3.0f * s, height - 9.0f * s), p.accent, 1.5f * s);
        }
        const ImU32 color = selected ? p.text : p.textSecondary;
        drawIcon(list, info.icon, offset(pos, 20.0f * s, height * 0.5f), kIconSize * s, color);
        list.AddText(offset(pos, 38.0f * s, (height - ImGui::GetFontSize()) * 0.5f), color,
                     info.label);
    }
    ImGui::PopStyleVar();
}

// 어두운 테마의 가로 탭: 같은 폭의 글자 탭, 선택된 탭 아래 강조색 밑줄, 그 아래 창 폭의 선
void SettingsUi::drawTopTabs() {
    const Palette& p = palette(dark_);
    const float s = scale_;
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const float top = kTitleHeight * s;
    const float width = kTopTabWidth * s;
    const float height = kTopTabHeight * s;
    for (std::size_t i = 0; i < kTabs.size(); ++i) {
        const TabInfo& info = kTabs[i];
        const float x = kTopTabLeft * s + width * static_cast<float>(i);
        ImGui::SetCursorPos({x, top});
        ImGui::PushID(static_cast<int>(info.tab));
        if (ImGui::InvisibleButton("##tab", {width, height})) {
            tab_ = info.tab;
        }
        ImGui::PopID();
        const bool selected = tab_ == info.tab;
        const ImVec2 text = ImGui::CalcTextSize(info.label);
        const ImVec2 pos = offset(origin, x + (width - text.x) * 0.5f, top);
        list.AddText(offset(pos, 0.0f, (height - text.y) * 0.5f),
                     selected || ImGui::IsItemHovered() ? p.text : p.textSecondary, info.label);
        if (selected) {
            list.AddRectFilled(offset(pos, 0.0f, height - 2.0f * s), offset(pos, text.x, height),
                               p.accent);
        }
    }
    list.AddLine(offset(origin, 0.0f, top + height),
                 offset(origin, ImGui::GetWindowWidth(), top + height), p.border, s);
}

void SettingsUi::drawModelTab(const SettingsState& state,
                              std::vector<SettingsAction>& actions) const {
    Layout ui{palette(dark_), scale_, !dark_};
    const float s = scale_;

    beginSection("##info", ui);
    rowTop(ui);
    if (state.modelLoading) {
        ImGui::TextDisabled("모델을 불러오는 중…");
    } else if (state.modelName.empty()) {
        ImGui::TextDisabled("모델 없음");
    } else {
        ImGui::PushFont(nullptr, kTitleFontSize);
        ImGui::TextUnformatted(state.modelName.c_str());
        ImGui::PopFont();
    }
    infoRow("작가", state.modelAuthor, s);
    infoRow("라이선스", state.modelLicense, s);
    infoRow("파일", state.modelFile, s);
    rowBottom(ui);
    endSection(ui);

    beginSection("##open", ui);
    const char* const label = "모델 열기…";
    const Row row = beginRow(ui, "다른 모델",
                             "VRM, glTF, PMX, FBX. 라이선스는 모델 제작자가 정한 이용 조건입니다.",
                             iconButtonSize(label, s));
    if (iconButton(label, Icon::Folder, ui.p, s)) {
        actions.push_back({SettingsAction::Kind::OpenModel, 0, {}, 0, false});
    }
    endRow(ui, row);
    endSection(ui);
}

void SettingsUi::drawMotionTab(const SettingsState& state,
                               std::vector<SettingsAction>& actions) const {
    Layout ui{palette(dark_), scale_, !dark_};
    const float s = scale_;
    bool anyChoice = false;
    beginSection("##clips", ui);
    const float controlWidth = std::min(240.0f * s, ImGui::GetContentRegionAvail().x * 0.62f);
    for (std::size_t m = 0; m < state.motions.size(); ++m) {
        const MotionSetting& motion = state.motions[m];
        anyChoice = anyChoice || motion.choices.size() > 1;
        ImGui::PushID(static_cast<int>(m));
        const Row row =
            beginRow(ui, motion.name.c_str(), nullptr, {controlWidth, ImGui::GetFrameHeight()});
        const auto current = std::ranges::find(motion.choices, motion.current, &ClipChoice::value);
        const std::string& preview =
            current != motion.choices.end() ? current->label : motion.current;
        ImGui::SetNextItemWidth(controlWidth);
        // 기본 화살표 버튼(진한 사각형) 대신 옅은 선 화살표를 직접 그림
        const bool opened = ImGui::BeginCombo(
            "##clip", preview.c_str(), ImGuiComboFlags_HeightLarge | ImGuiComboFlags_NoArrowButton);
        const ImVec2 itemMax = ImGui::GetItemRectMax();
        const ImVec2 itemMin = ImGui::GetItemRectMin();
        drawIcon(*ImGui::GetWindowDrawList(), Icon::ChevronDown,
                 {itemMax.x - 16.0f * s, (itemMin.y + itemMax.y) * 0.5f}, 14.0f * s,
                 ui.p.textSecondary);
        if (opened) {
            // 묶음 안은 줄 간격이 0이라 목록 항목 간격을 다시 줌
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8.0f * s, 4.0f * s});
            for (std::size_t c = 0; c < motion.choices.size(); ++c) {
                const ClipChoice& choice = motion.choices[c];
                const bool selected = choice.value == motion.current;
                ImGui::PushID(static_cast<int>(c));
                if (ImGui::Selectable(choice.label.c_str(), selected) && !selected) {
                    actions.push_back({SettingsAction::Kind::SetClip, m, choice.value, 0, false});
                }
                ImGui::PopID();
                if (selected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::PopStyleVar();
            ImGui::EndCombo();
        }
        endRow(ui, row);
        if (motion.duration > 0.0f) {
            // 클립을 처음 한 번 끝까지 재생한 뒤 이 시각부터 반복 (ADR-0014)
            const float shown = std::min(motion.loopStart, motion.duration);
            const Row loopRow = beginRow(ui, "반복 시작", "처음 한 번 재생한 뒤 여기부터 반복",
                                         {controlWidth, kSliderHeight * s});
            const std::optional<float> picked =
                slider("##loop", shown, 0.0f, motion.duration, 0.1f, std::format("{:.1f}초", shown),
                       controlWidth, ui);
            endRow(ui, loopRow);
            if (picked) {
                SettingsAction action{SettingsAction::Kind::SetLoopStart, m, {}, 0, false};
                action.value = *picked;
                actions.push_back(action);
            }
        }
        ImGui::PopID();
    }
    endSection(ui);
    gap(4.0f * s);
    smallText(anyChoice ? "모델 파일 안의 애니메이션에서 고릅니다. 기본 동작은 코드로 만든 "
                          "동작입니다. 상호작용은 더블클릭할 때 한 번 재생합니다."
                        : "이 모델 파일에는 애니메이션이 없습니다. 다른 모션 파일은 "
                          "deskpet.ini의 [animation]에서 지정합니다.");
}

void SettingsUi::drawDisplayTab(const SettingsState& state,
                                std::vector<SettingsAction>& actions) const {
    Layout ui{palette(dark_), scale_, !dark_};
    beginSection("##size", ui);
    if (const std::optional<int> scale =
            sliderRow(ui, "크기", nullptr, "##scale", state.scalePercent, state.minScalePercent,
                      state.maxScalePercent, state.scaleStepPercent, "%")) {
        actions.push_back({SettingsAction::Kind::SetScale, 0, {}, *scale, false});
    }
    endSection(ui);

    struct ToggleInfo {
        const char* id;
        const char* label;
        const char* sub;
        bool value;
        SettingsAction::Kind kind;
    };
    const std::array<ToggleInfo, 5> rows = {{
        {"##walk", "걷기", "가끔 좌우로 걸어 다닙니다", state.walk, SettingsAction::Kind::SetWalk},
        {"##walkOnWindows", "다른 창 위를 걷기", "창 제목 표시줄 위에 올라섭니다",
         state.walkOnWindows, SettingsAction::Kind::SetWalkOnWindows},
        {"##lookAt", "커서 바라보기", nullptr, state.lookAt, SettingsAction::Kind::SetLookAt},
        {"##idleMotion", "대기 중 숨쉬기", nullptr, state.idleMotion,
         SettingsAction::Kind::SetIdleMotion},
        {"##alwaysOnTop", "다른 창보다 항상 위에", nullptr, state.alwaysOnTop,
         SettingsAction::Kind::SetAlwaysOnTop},
    }};
    beginSection("##behavior", ui);
    for (const ToggleInfo& row : rows) {
        if (toggleRow(ui, row.label, row.sub, row.id, row.value)) {
            actions.push_back({row.kind, 0, {}, 0, !row.value});
        }
    }
    endSection(ui);

    // 버튼 순서 = core::UiTheme 순서
    beginSection("##theme", ui);
    if (const auto picked =
            segmentedRow(ui, "설정 창 테마", "시스템은 Windows 앱 모드를 따릅니다", "##themePick",
                         std::array<const char*, 3>{"시스템", "밝게", "어둡게"},
                         static_cast<std::size_t>(state.theme))) {
        actions.push_back(
            {SettingsAction::Kind::SetTheme, 0, {}, static_cast<int>(*picked), false});
    }
    endSection(ui);
}

void SettingsUi::drawGraphicsTab(const SettingsState& state,
                                 std::vector<SettingsAction>& actions) const {
    Layout ui{palette(dark_), scale_, !dark_};
    const float s = scale_;

    beginSection("##vsync", ui);
    if (toggleRow(ui, "수직 동기화", "끄면 CPU 사용률이 크게 오릅니다", "##vsyncToggle",
                  state.vsync)) {
        actions.push_back({SettingsAction::Kind::SetVsync, 0, {}, 0, !state.vsync});
    }
    endSection(ui);

    beginSection("##msaa", ui);
    constexpr std::array<int, 4> kSamples = {1, 2, 4, 8};
    const auto msaaIndex =
        static_cast<std::size_t>(std::ranges::find(kSamples, state.msaa) - kSamples.begin());
    if (const auto picked = segmentedRow(
            ui, "안티에일리어싱", "높을수록 매끄럽고 GPU 부담이 늘어납니다", "##msaaPick",
            std::array<const char*, 4>{"끔", "2x", "4x", "8x"}, msaaIndex)) {
        actions.push_back({SettingsAction::Kind::SetMsaa, 0, {}, kSamples[*picked], false});
    }
    endSection(ui);

    beginSection("##outline", ui);
    // 선택지가 다섯이라 이름 아래 한 줄을 다 씀. 버튼 순서 ↔ core::OutlineMode (열거형 순서와 다름)
    constexpr std::array<core::OutlineMode, 5> kOutlines = {
        core::OutlineMode::Auto, core::OutlineMode::Model, core::OutlineMode::All,
        core::OutlineMode::Silhouette, core::OutlineMode::Off};
    const auto outlineIndex =
        static_cast<std::size_t>(std::ranges::find(kOutlines, state.outline) - kOutlines.begin());
    rowTop(ui);
    ImGui::TextUnformatted("외곽선");
    gap(8.0f * s);
    if (const auto picked =
            segmented("##outlinePick",
                      std::array<const char*, 5>{"자동", "모델 지정", "모든 재질", "외곽만", "끔"},
                      outlineIndex, ImGui::GetContentRegionAvail().x, ui)) {
        actions.push_back(
            {SettingsAction::Kind::SetOutline, 0, {}, static_cast<int>(kOutlines[*picked]), false});
    }
    gap(6.0f * s);
    smallText(
        "자동: 모델에 외곽선 정보가 있으면 모델 지정, 없으면 외곽만. 외곽만: 캐릭터 바깥 "
        "테두리에만 그립니다. 모든 재질: 눈·입·헤일로는 자동으로 뺍니다.");
    rowBottom(ui);

    // 외곽선을 끄면 두께는 의미가 없으므로 흐리게 하고 누를 수 없게 함
    const bool outlineOff = state.outline == core::OutlineMode::Off;
    ImGui::BeginDisabled(outlineOff);
    if (const std::optional<int> scale =
            sliderRow(ui, "외곽선 두께", "모델이 정한 굵기에 곱합니다", "##outlineScale",
                      state.outlineScale, 0, 300, 10, "%", !outlineOff)) {
        actions.push_back({SettingsAction::Kind::SetOutlineScale, 0, {}, *scale, false});
    }
    ImGui::EndDisabled();
    endSection(ui);

    beginSection("##padding", ui);
    if (const auto picked =
            segmentedRow(ui, "텍스처 여백 채우기", "모델 색이 이상하면 바꿔 보세요",
                         "##paddingPick", std::array<const char*, 3>{"자동", "모두 채움", "끔"},
                         static_cast<std::size_t>(state.texturePadding))) {
        actions.push_back(
            {SettingsAction::Kind::SetTexturePadding, 0, {}, static_cast<int>(*picked), false});
    }
    endSection(ui);
}

void SettingsUi::drawAdvancedTab(const SettingsState& state,
                                 std::vector<SettingsAction>& actions) const {
    Layout ui{palette(dark_), scale_, !dark_};
    const MovementSetting& m = state.movement;
    struct SliderInfo {
        const char* label;
        const char* sub;
        const char* id;
        int value;
        int min;
        int max;
        int step;
        SettingsAction::Kind kind;
    };
    const std::array<SliderInfo, 3> rows = {{
        {"중력", "px/s²", "##gravity", m.gravity, 500, 6000, 100, SettingsAction::Kind::SetGravity},
        {"걷기 속도", "px/s", "##walkSpeed", m.walkSpeed, 20, 200, 5,
         SettingsAction::Kind::SetWalkSpeed},
        {"끌기 시작", "이만큼(px) 움직여야 끌기로 봅니다", "##drag", m.dragThreshold, 0, 20, 1,
         SettingsAction::Kind::SetDragThreshold},
    }};
    beginSection("##movement", ui);
    for (const SliderInfo& row : rows) {
        if (const std::optional<int> value =
                sliderRow(ui, row.label, row.sub, row.id, row.value, row.min, row.max, row.step)) {
            actions.push_back({row.kind, 0, {}, *value, false});
        }
    }
    endSection(ui);

    beginSection("##reset", ui);
    const char* const label = "기본값으로";
    const ImVec2 padding = ImGui::GetStyle().FramePadding;
    const Row row =
        beginRow(ui, "움직임 초기화", "중력·걷기 속도·끌기 시작을 기본값으로 되돌립니다",
                 {ImGui::CalcTextSize(label).x + padding.x * 2.0f, ImGui::GetFrameHeight()});
    if (ImGui::Button(label)) {
        actions.push_back({SettingsAction::Kind::ResetMovement, 0, {}, 0, false});
    }
    endRow(ui, row);
    endSection(ui);
}

void SettingsUi::drawAboutTab(const SettingsState& state) const {
    Layout ui{palette(dark_), scale_, !dark_};
    const float s = scale_;
    beginSection("##about", ui);
    rowTop(ui);
    ImGui::PushFont(nullptr, kTitleFontSize);
    ImGui::TextUnformatted("TinyDeskPet");
    ImGui::PopFont();
    gap(2.0f * s);
    ImGui::TextDisabled("버전 %s", state.version.c_str());
    gap(10.0f * s);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted("C++20과 Direct3D 11로 만든 가벼운 데스크톱 펫입니다.");
    ImGui::PopTextWrapPos();
    gap(4.0f * s);
    ImGui::TextDisabled("github.com/ChoHye0N/TinyDeskPet");
    rowBottom(ui);
    endSection(ui);
    gap(4.0f * s);
    smallText("설정은 실행 파일 옆 deskpet.ini에 바로 저장됩니다.");
}

}  // namespace deskpet::ui
