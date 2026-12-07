#include "anim/Skeleton.h"

#include <algorithm>

namespace deskpet::anim {

Skeleton::Skeleton(const model::Model& model) {
    const std::size_t count = model.bones.size();
    positions_.reserve(count);
    parents_.reserve(count);
    names_.reserve(count);
    human_.fill(-1);
    for (std::size_t i = 0; i < count; ++i) {
        const model::Bone& bone = model.bones[i];
        positions_.push_back(bone.position);
        names_.push_back(bone.name);
        const bool validParent = bone.parent >= 0 &&
                                 static_cast<std::size_t>(bone.parent) < count &&
                                 static_cast<std::size_t>(bone.parent) != i;
        parents_.push_back(validParent ? bone.parent : -1);
        const auto human = static_cast<std::size_t>(bone.human);
        if (bone.human != model::HumanBone::None && human < human_.size() && human_[human] < 0) {
            human_[human] = static_cast<int>(i);
        }
    }

    props_.assign(count, 0);
    for (const int bone : model.propBones) {
        if (bone >= 0 && static_cast<std::size_t>(bone) < count) {
            props_[static_cast<std::size_t>(bone)] = 1;
        }
    }

    // 깊이(루트까지 거리) 순으로 정렬하면 부모가 항상 먼저 옴. 순환이 있으면 깊이를 count로 제한
    std::vector<std::size_t> depth(count, 0);
    for (std::size_t i = 0; i < count; ++i) {
        for (int p = parents_[i]; p >= 0 && depth[i] < count;
             p = parents_[static_cast<std::size_t>(p)]) {
            ++depth[i];
        }
    }
    order_.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        order_[i] = static_cast<int>(i);
    }
    std::ranges::stable_sort(order_, [&](int a, int b) {
        return depth[static_cast<std::size_t>(a)] < depth[static_cast<std::size_t>(b)];
    });
}

int Skeleton::find(model::HumanBone bone) const noexcept {
    const auto index = static_cast<std::size_t>(bone);
    return index < human_.size() && bone != model::HumanBone::None ? human_[index] : -1;
}

core::Vec3 Skeleton::bindPosition(int bone) const noexcept {
    return bone >= 0 && static_cast<std::size_t>(bone) < positions_.size()
               ? positions_[static_cast<std::size_t>(bone)]
               : core::Vec3{};
}

int Skeleton::parent(int bone) const noexcept {
    return bone >= 0 && static_cast<std::size_t>(bone) < parents_.size()
               ? parents_[static_cast<std::size_t>(bone)]
               : -1;
}

std::string_view Skeleton::name(int bone) const noexcept {
    return bone >= 0 && static_cast<std::size_t>(bone) < names_.size()
               ? std::string_view(names_[static_cast<std::size_t>(bone)])
               : std::string_view{};
}

void Skeleton::computePose(std::span<const core::Quat> rotations,
                           std::vector<core::Quat>& accumulated, std::vector<core::Vec3>& posed,
                           core::Vec3 rootOffset, std::span<const core::Vec3> offsets,
                           std::span<const float> scales) const {
    const std::size_t count = positions_.size();
    accumulated.assign(count, core::Quat{});
    posed.assign(count, core::Vec3{});
    scale_.assign(count, 1.0f);
    for (const int index : order_) {
        const auto j = static_cast<std::size_t>(index);
        const core::Quat delta = j < rotations.size() ? rotations[j] : core::Quat{};
        const core::Vec3 offset = j < offsets.size() ? offsets[j] : core::Vec3{};
        const float own = j < scales.size() ? scales[j] : 1.0f;
        const int parent = parents_[j];
        if (parent < 0) {
            accumulated[j] = delta;
            posed[j] = positions_[j] + rootOffset + offset;  // 루트는 (옮긴) 제자리에서 회전
            scale_[j] = own;
        } else {
            const auto p = static_cast<std::size_t>(parent);
            // 부모 자세가 먼저, 그 위에 이 본의 델타 (해밀턴 곱은 오른쪽이 먼저 적용)
            accumulated[j] = delta * accumulated[p];
            posed[j] = posed[p] +
                       accumulated[p].rotate((positions_[j] - positions_[p] + offset) * scale_[p]);
            scale_[j] = own * scale_[p];
        }
    }
}

void Skeleton::computeSkinMatrices(std::span<const core::Quat> rotations,
                                   std::vector<core::Mat4>& out, core::Vec3 rootOffset,
                                   std::span<const std::uint8_t> hidden,
                                   std::span<const core::Vec3> offsets,
                                   std::span<const float> scales) const {
    computePose(rotations, accumulated_, posed_, rootOffset, offsets, scales);
    out.resize(positions_.size());
    collapsed_.assign(positions_.size(), 0);
    if (!hidden.empty()) {
        for (const int index : order_) {
            const auto j = static_cast<std::size_t>(index);
            const int parent = parents_[j];
            const bool self = j < hidden.size() && hidden[j] != 0;
            const bool inherited = parent >= 0 && collapsed_[static_cast<std::size_t>(parent)] != 0;
            collapsed_[j] = self || inherited ? 1 : 0;
        }
    }
    for (std::size_t j = 0; j < positions_.size(); ++j) {
        if (collapsed_[j] != 0) {
            // v' = P (크기 0): 정점이 모두 관절 한 점에 모여 삼각형이 넓이 0이 됨
            core::Mat4 m = core::Mat4::translation(posed_[j]);
            m.m[0][0] = m.m[1][1] = m.m[2][2] = 0.0f;
            out[j] = m;
            continue;
        }
        // v' = s·A(v - p) + P  →  T(-p) · S(s) · R(A) · T(P)
        core::Mat4 turn = accumulated_[j].toMat4();
        if (scale_[j] != 1.0f) {
            for (std::size_t row = 0; row < 3; ++row) {
                for (std::size_t column = 0; column < 3; ++column) {
                    turn.m[row][column] *= scale_[j];
                }
            }
        }
        out[j] = core::Mat4::translation(positions_[j] * -1.0f) * turn *
                 core::Mat4::translation(posed_[j]);
    }
}

}  // namespace deskpet::anim
