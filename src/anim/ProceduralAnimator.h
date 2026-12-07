#pragma once

// 코드로 계산하는 휴머노이드 동작 (ADR-0010). 명세: docs/03-detailed-design/anim.md
// 휴머노이드 본 이름(model::HumanBone)만 쓰므로 VRM·PMX·FBX 모두 같은 동작을 합니다.
// 없는 본은 건너뛰므로, 본이 부족한 모델도 할 수 있는 만큼만 움직입니다.
// 동작별로 모션 파일(VRMA·VMD·FBX)을 지정하면 그 동작은 코드 대신 파일을 재생합니다 (ADR-0013).
// 전환 보간·착지 웅크림·발 붙이기·흔들림은 어느 쪽이든 같이 적용됩니다.

#include "anim/MotionPlayer.h"
#include "anim/Skeleton.h"
#include "anim/SpringBone.h"
#include "model/Model.h"
#include "model/Motion.h"

#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

namespace deskpet::anim {

// 캐릭터 상태를 애니메이션 관점으로 옮긴 것 (character 모듈에 의존하지 않도록 app이 변환)
// Interact: 더블클릭 상호작용. 클립이 있을 때만 쓰임 (없으면 앱이 점프시킴), 없으면 대기 자세
enum class Motion : std::uint8_t { Idle, Walk, Dragged, Airborne, Interact };
inline constexpr std::size_t kMotionCount = 5;

// 화면(NDC) x 범위. 비어 있으면 min > max
struct ScreenRange {
    float min = std::numeric_limits<float>::max();
    float max = -std::numeric_limits<float>::max();
};

// 동작별 경계 상자와 화면 x 범위를 한 번의 스키닝으로 함께 잰 결과 (poseExtents)
struct PoseExtents {
    std::array<model::Bounds, kMotionCount> motions{};
    std::array<ScreenRange, kMotionCount> screenX{};
};

struct AnimationInput {
    Motion motion = Motion::Idle;
    float time = 0.0f;  // 누적 시간 (s). 주기 동작의 위상
    // 같은 동작을 처음부터 다시 시작할 때 앱이 바꿈 (상호작용 중 다시 더블클릭). animate가 봄
    std::uint32_t motionSerial = 0;
    float squash = 0.0f;  // 착지 반동 (0 ~ 약 0.18). 커지는 순간 착지 동작 시작
    bool blink = false;   // 눈 감는 순간
    bool idleMotion = true;  // false면 대기 중 숨쉬기 동작을 끔 → 화면이 멈춰 Present 생략 가능
    core::Vec3 movement;  // 이번 프레임에 캐릭터가 화면에서 움직인 거리 (모델 공간 m) → 흔들림 관성
    // 바라볼 점 (모델 공간 m, 보통 커서). 없으면 정면 (LookAt)
    std::optional<core::Vec3> lookTarget;
    // 지금 동작이 시작된 뒤 흐른 시간 (s). 음수면 time을 씀. animate가 동작이 바뀔 때마다 0부터
    // 채우므로 앱은 비워 둠 (모션 클립이 동작 시작에 맞춰 처음부터 재생되도록, ADR-0014)
    float motionTime = -1.0f;
};

using Expressions = std::array<float, static_cast<std::size_t>(model::Expression::Count)>;

struct AnimationOutput {
    std::vector<core::Mat4> skin;  // 본별 스킨 행렬 (Model::bones 순서)
    Expressions expressions{};
    // Model::morphs 가중치 (클립의 weights 트랙, ADR-0015). 비어 있으면 모두 0
    std::vector<float> morphWeights;
};

class ProceduralAnimator {
public:
    // 동작이 바뀔 때 이전 자세에서 새 자세로 넘어가는 시간 (s)
    static constexpr float kTransitionSeconds = 0.2f;
    // 바라보기 각도 제한 (도): 좌우, 위, 아래. 넘는 목표는 이 각도까지만 돌림
    static constexpr float kLookMaxYawDegrees = 55.0f;
    static constexpr float kLookMaxUpDegrees = 25.0f;
    static constexpr float kLookMaxDownDegrees = 20.0f;

    explicit ProceduralAnimator(const model::Model& model);

    // motion 동작에 재생할 모션 클립. nullptr이면 코드로 만든 동작으로 되돌림
    void setClip(Motion motion, std::shared_ptr<const model::MotionClip> clip);

    // 입력만으로 정해지는 자세 (전환 보간 없음, 상태를 바꾸지 않음)
    void evaluate(const AnimationInput& input, AnimationOutput& out) const;

    // 매 프레임 호출. 동작이 바뀌면 직전에 그린 자세에서 kTransitionSeconds 동안 slerp로 넘어감.
    // dt = 이번 프레임에 흐른 시뮬레이션 시간 (s)
    void animate(const AnimationInput& input, float dt, AnimationOutput& out);

    // 모든 동작(대기·걷기 한 주기·매달림·공중) 자세를 담는 경계 상자. T포즈 경계 대신 카메라
    // 맞춤에 씀 (대기 자세만 쓰면 벌린 팔·걷는 다리가 창 밖으로 잘림).
    // maxTurnRadians: 앱이 몸을 Y축으로 ±이 각도 안에서 돌려 그림 → 뒤로 뻗은 꼬리·치마가
    // 옆으로 나오는 만큼도 포함
    [[nodiscard]] model::Bounds displayBounds(float maxTurnRadians = 0.0f) const;
    // 동작별로 나눈 displayBounds (Motion 순서). 앱이 지금 동작의 자세만 담는 그리기 영역·벽에 씀.
    // maxTurnRadians는 걷기 상자에만 (앱은 걸을 때만 몸을 돌림)
    [[nodiscard]] std::array<model::Bounds, kMotionCount> motionBounds(
        float maxTurnRadians = 0.0f) const;

    // 동작별로 실제 정점을 viewProjection으로 투영한 화면 x 범위 (NDC). 앱이 벽 계산에 씀: 경계
    // 상자 꼭짓점을 투영하면 앞쪽 모서리가 원근으로 넓게 잡혀 화면 끝에서 떠 보임.
    // maxTurnRadians는 걷기에만. motionBounds와 같은 자세를 쓰므로 무거움 (작업 스레드에서)
    [[nodiscard]] std::array<ScreenRange, kMotionCount> screenXRange(
        const core::Mat4& viewProjection, float maxTurnRadians = 0.0f) const;
    // motionBounds + screenXRange를 한 번에 (자세마다 정점을 한 번만 스키닝). 앱이 모델 읽기·클립
    // 변경 때 작업 스레드에서 부름
    [[nodiscard]] PoseExtents poseExtents(const core::Mat4& viewProjection,
                                          float maxTurnRadians = 0.0f) const;

    // 화면 크기 기준 자세의 경계 상자: 클립 없이 코드로 만든 대기 자세 (숨쉬기 없음, 팔 내림).
    // 클립과 무관해서 클립을 바꿔도 캐릭터 크기가 그대로 (displayBounds는 클립에 따라 바뀜).
    // 아래(min.y)는 발바닥 — 발보다 낮게 늘어진 꼬리·머리카락은 넣지 않음 (발 본이 없으면 가장 낮은
    // 정점)
    [[nodiscard]] model::Bounds standingBounds() const;

private:
    struct Limb {
        int upper = -1;
        int lower = -1;
        core::Vec3 bindDirection;  // 바인드 포즈에서 upper → lower 방향 (단위 벡터)
        float side = 1.0f;         // +1 = 모델 +X 쪽(캐릭터 왼쪽)
    };

    [[nodiscard]] Limb makeLimb(model::HumanBone upper, model::HumanBone lower) const;
    void setRotation(int bone, const core::Quat& q) const;
    void poseArm(const Limb& arm, float outward, float swing, float elbow) const;
    void poseLeg(int upper, int lower, float swing, float knee) const;
    void computeRotations(const AnimationInput& input) const;  // 착지 반동 제외 → rotations_
    void applyCrouch(float amount) const;                      // 착지 웅크림 (0 ~ 1)
    struct LookAngles {
        float yaw = 0.0f;    // + = 캐릭터 왼쪽(+X)
        float pitch = 0.0f;  // + = 위
    };
    [[nodiscard]] LookAngles lookAnglesFor(const AnimationInput& input) const;
    // 목·머리·눈에 나눠 돌림. 눈이 볼 각도를 돌려줌 (눈 본이 없으면 시선 표정으로)
    LookAngles applyLook(LookAngles look) const;
    void drapeNamedBones() const;  // 클립이 없는 동작의 이름 본 = 클립 첫 프레임
    // 몸 전체를 옮길 거리: 클립의 엉덩이 이동 + (서 있거나 걸을 때) 발을 바닥에 맞추는 내림
    [[nodiscard]] core::Vec3 rootOffset(Motion motion) const;
    void writeOutput(const AnimationInput& input, const Expressions& base, AnimationOutput& out,
                     core::Vec3 offset, LookAngles eyes) const;
    void includePosedVertices(const std::vector<core::Mat4>& skin, float maxTurnRadians,
                              model::Bounds& bounds) const;
    [[nodiscard]] std::vector<AnimationInput> boundsSamples() const;

    const model::Model& model_;
    Skeleton skeleton_;
    SpringBoneSimulator springs_;  // animate 전용 (머리카락·옷 흔들림)
    Limb leftArm_;
    Limb rightArm_;
    std::array<std::optional<MotionPlayer>, kMotionCount> clips_;  // Motion 순서
    std::vector<std::uint8_t> proceduralHidden_;  // 클립이 없는 동작에서 숨길 본 (setClip이 갱신)
    mutable std::vector<core::Quat> rotations_;  // evaluate 중간 결과 (할당 재사용)
    mutable std::vector<core::Quat> drape_;      // drapeNamedBones 중간 결과
    mutable std::vector<core::Vec3> offsets_;    // 〃 이름 본 이동 (클립 없으면 비움)
    mutable std::vector<float> morphWeights_;    // 〃 모프 가중치 (클립 없으면 비움)
    mutable core::Vec3 clipOffset_;  // 〃 클립의 엉덩이 이동 (클립이 없으면 0)
    mutable std::vector<core::Quat> poseRotations_;  // rootOffset 중간 결과
    mutable std::vector<core::Vec3> posePositions_;
    // evaluate 중간 결과: 본별 크기 배율 (클립에 크기 키가 없으면 비움)
    mutable std::vector<float> scales_;

    // 전환 상태 (animate 전용). 자세는 착지 반동을 빼고 저장해 반동이 두 번 더해지지 않게 함
    bool hasPose_ = false;
    Motion motion_ = Motion::Idle;
    std::uint32_t motionSerial_ = 0;
    float elapsed_ = kTransitionSeconds;  // 전환 시작 후 흐른 시간. kTransitionSeconds 이상 = 끝
    float motionStart_ = 0.0f;  // 지금 동작이 시작된 시각 (AnimationInput::time 기준)
    std::vector<core::Quat> fromRotations_;
    std::vector<core::Quat> lastRotations_;
    core::Vec3
        fromClipOffset_;  // 엉덩이 이동도 회전처럼 전환 동안 섞음 (들린 몸이 툭 떨어지지 않게)
    core::Vec3 lastClipOffset_;
    Expressions fromExpressions_{};
    Expressions lastExpressions_{};

    // 착지 동작 (animate 전용): squash가 커지는 순간부터 시간을 잼. 음수 = 착지 중 아님
    float landingTime_ = -1.0f;
    float landingStrength_ = 0.0f;
    float lastSquash_ = 0.0f;

    LookAngles look_;  // 지금 바라보는 각도 (animate 전용, 목표로 서서히 다가감)
};

}  // namespace deskpet::anim
