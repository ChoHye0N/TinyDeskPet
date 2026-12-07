#pragma once

// 뼈대 정방향 운동학(FK)과 스키닝 행렬. 명세: docs/03-detailed-design/anim.md, ADR-0010
//
// 회전 규약: 본마다 "모델 공간 축 기준 델타 회전"을 줍니다. 부모의 자세가 먼저 적용된 뒤
// 그 위에 델타가 더해집니다 (누적 회전 Aⱼ = Δⱼ × A부모). 원본 본의 로컬 축 방향을 몰라도 되므로
// VRM·PMX·FBX를 같은 코드로 움직일 수 있습니다.
//
// 스킨 행렬 Sⱼ = T(-pⱼ) · R(Aⱼ) · T(Pⱼ)   (행 벡터 규약)
//   pⱼ: 바인드 포즈 관절 위치, Pⱼ: 자세를 적용한 관절 위치 = P부모 + A부모(pⱼ - p부모)

#include "core/Math3D.h"
#include "model/Model.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace deskpet::anim {

class Skeleton {
public:
    explicit Skeleton(const model::Model& model);

    [[nodiscard]] std::size_t size() const noexcept { return positions_.size(); }
    [[nodiscard]] int find(model::HumanBone bone) const noexcept;
    [[nodiscard]] core::Vec3 bindPosition(int bone) const noexcept;
    [[nodiscard]] int parent(int bone) const noexcept;
    // 본 이름 (원본 그대로, 범위 밖이면 빈 문자열). 휴머노이드가 아닌 모션 트랙을 이름으로 맞출 때
    [[nodiscard]] std::string_view name(int bone) const noexcept;
    // 부모가 자식보다 먼저 오는 본 순서
    [[nodiscard]] std::span<const int> order() const noexcept { return order_; }

    // FK만 계산: accumulated[본] = 누적 회전 Aⱼ, posed[본] = 자세를 적용한 관절 위치 Pⱼ.
    // rootOffset: 루트 본(부모 없음)을 옮길 거리 → 몸 전체가 이동 (착지 때 몸 낮추기).
    // offsets[본]: 기본 자세 모델 축의 이동 (눈꺼풀 등, ADR-0015). 부모 자세를 따라 돌아서 더해짐:
    //   Pⱼ = P부모 + A부모(pⱼ − p부모 + offsetⱼ). 비면 0
    // scales[본]: 그 본과 아래 본의 크기 배율 (소품 꺼내기, ADR-0015). 아래 본까지의 거리도 같이
    // 줄어듦. 비면 1
    void computePose(std::span<const core::Quat> rotations, std::vector<core::Quat>& accumulated,
                     std::vector<core::Vec3>& posed, core::Vec3 rootOffset = {},
                     std::span<const core::Vec3> offsets = {},
                     std::span<const float> scales = {}) const;

    // 본별로 소품 메시가 붙은 본인지 (1 = 그렇다, 크기 = 본 수, Model::propBones)
    [[nodiscard]] std::span<const std::uint8_t> props() const noexcept { return props_; }

    // rotations[본] = 델타 회전 (크기는 size()). out은 재사용되며 size()개로 맞춰짐.
    // hidden[본] ≠ 0이면 그 본과 아래 본에 붙은 정점을 관절 한 점으로 접어 숨김 (비면 숨김 없음)
    void computeSkinMatrices(std::span<const core::Quat> rotations, std::vector<core::Mat4>& out,
                             core::Vec3 rootOffset = {}, std::span<const std::uint8_t> hidden = {},
                             std::span<const core::Vec3> offsets = {},
                             std::span<const float> scales = {}) const;

private:
    std::vector<core::Vec3> positions_;
    std::vector<int> parents_;
    std::vector<std::string> names_;
    std::vector<int> order_;  // 부모가 자식보다 먼저 오는 계산 순서
    std::vector<std::uint8_t> props_;
    // computePose의 본별 누적 크기 배율
    mutable std::vector<float> scale_;
    std::array<int, model::kHumanBoneCount> human_{};  // HumanBone → 본 인덱스 (-1 = 없음)

    // computeSkinMatrices의 중간 결과 (할당 재사용)
    mutable std::vector<core::Quat> accumulated_;
    mutable std::vector<core::Vec3> posed_;
    mutable std::vector<std::uint8_t> collapsed_;  // 숨김 (조상이 숨겨진 본 포함)
};

}  // namespace deskpet::anim
