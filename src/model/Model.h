#pragma once

// 렌더링용 캐릭터 모델 (플랫폼 독립). 명세: docs/03-detailed-design/model.md
// 모든 형식(VRM/glTF, PMX, FBX)을 같은 규약으로 통일합니다 (ADR-0009):
//   미터 단위, 오른손 좌표계, +Y 위, 캐릭터 정면 +Z, 반시계(CCW)가 앞면, UV 원점은 이미지 왼쪽 위

#include "core/Math3D.h"
#include "model/Humanoid.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace deskpet::model {

// 정점 하나에 영향을 주는 최대 본 수 (GPU 스키닝 관례, ADR-0010)
inline constexpr std::size_t kMaxInfluences = 4;

struct Vertex {
    core::Vec3 position;
    core::Vec3 normal{0.0f, 1.0f, 0.0f};
    float u = 0.0f;
    float v = 0.0f;
    // 스킨: Model::bones 인덱스와 가중치. 가중치 큰 순서, 합이 1 (모두 0이면 움직이지 않음)
    std::array<std::uint16_t, kMaxInfluences> joints{};
    std::array<float, kMaxInfluences> weights{};
};

enum class AlphaMode : std::uint8_t { Opaque, Mask, Blend };

struct Material {
    std::string name;
    core::Vec4 baseColor{1.0f, 1.0f, 1.0f, 1.0f};
    int baseColorTexture = -1;  // Model::textures 인덱스, 없으면 -1
    AlphaMode alphaMode = AlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    // 외곽선 (반전 헐): 법선 방향으로 밀어낼 굵기 (m, 0이면 없음)와 색.
    // VRM MToon의 _OutlineWidth / outlineWidthFactor, PMX 에지에서 읽음
    float outlineWidth = 0.0f;
    core::Vec4 outlineColor{0.0f, 0.0f, 0.0f, 1.0f};
    // 발광 (glTF emissive, VRM 0.x는 MToon _EmissionColor). 텍스처 × 색을 더함
    core::Vec3 emissiveColor;
    int emissiveTexture = -1;
    bool unlit = false;  // KHR_materials_unlit: 그림자 없이 기본색 그대로 (MToon이 아닐 때)

    // MToon (VRM 툰 셰이딩, renderer.md §4.6). 값은 VRM 1.0 정의, 색은 모두 선형 공간.
    // mtoon = false면 렌더러가 기본 2단 툰(그림자 = 기본색을 어둡게)으로 그림 (PMX, FBX 등)
    bool mtoon = false;
    core::Vec3 shadeColor{1.0f, 1.0f, 1.0f};  // 그림자 면 색 = shadeColor × shadeTexture
    int shadeTexture = -1;                    // 없으면 흰색 (색만)
    // 밝기 = linearstep(−1 + toony, 1 − toony, N·L + shift): 0이면 그림자 색, 1이면 기본색
    float shadingShift = 0.0f;
    float shadingToony = 0.9f;
    // 림 = rimColor × (1 − N·V + rimLift)^rimFresnelPower + matcapColor × MatCap 텍스처.
    // rimLightingMix: 1이면 그림자 쪽에서 림이 약해짐
    core::Vec3 rimColor;
    float rimFresnelPower = 5.0f;
    float rimLift = 0.0f;
    float rimLightingMix = 1.0f;
    core::Vec3 matcapColor{1.0f, 1.0f, 1.0f};
    int matcapTexture = -1;  // 없으면 MatCap 없음
};

// 텍스처 이미지. 둘 중 하나만 채워지며, 둘 다 비어 있으면 읽기에 실패한 것(렌더러가 흰색 처리)
//   - encoded: PNG/JPEG/BMP 등 WIC가 읽는 형식의 원본 바이트 (디코딩은 렌더러)
//   - rgba:    WIC가 못 읽는 형식(TGA)을 미리 푼 RGBA8 픽셀 (width × height × 4)
struct Texture {
    std::string name;      // 원본 파일 이름 또는 경로 (로그용)
    std::string mimeType;  // 비어 있을 수 있음
    std::vector<std::uint8_t> encoded;
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
    // true면 rgba가 렌더러가 바로 올릴 최종 픽셀 (축소·여백 채우기 끝, 렌더러가 작업 스레드에서
    // 미리 처리). 로더는 false로 둠
    bool prepared = false;

    [[nodiscard]] bool empty() const noexcept { return encoded.empty() && rgba.empty(); }
};

// 뼈대의 한 본 (바인드 포즈). 애니메이션(M4)의 기반 데이터
struct Bone {
    std::string name;     // 원본 이름 (UTF-8)
    int parent = -1;      // Model::bones 인덱스, 루트면 -1
    core::Vec3 position;  // 바인드 포즈에서의 모델 공간 위치
    HumanBone human = HumanBone::None;
};

// SpringBone 충돌체 (구 또는 캡슐). 본을 따라 움직임
struct SpringCollider {
    int bone = -1;        // Model::bones 인덱스
    core::Vec3 offset;    // 본 위치에서의 오프셋 (바인드 포즈 모델 공간, m)
    float radius = 0.0f;  // m
    // 캡슐 (VRM 1.0): offset ~ tail 선분에서 radius 안쪽이 충돌. tail은 offset과 같은 공간
    bool capsule = false;
    core::Vec3 tail;
};

// SpringBone 그룹: 같은 파라미터로 흔들리는 본들
//   VRM 0.x secondaryAnimation: roots의 자손 본 전체
//   VRM 1.0 VRMC_springBone:    joints에 루트 → 끝 순서로 적은 본만
struct SpringGroup {
    float stiffness = 1.0f;     // 원래 방향으로 돌아가려는 힘
    float gravityPower = 0.0f;  // 중력 세기
    core::Vec3 gravityDir{0.0f, -1.0f, 0.0f};
    float dragForce = 0.4f;   // 0 ~ 1. 클수록 흔들림이 빨리 줄어듦
    float hitRadius = 0.02f;  // 본 끝의 충돌 반지름 (m)
    std::vector<int> roots;   // 흔들림이 시작되는 본
    // 비어 있지 않으면 roots 대신 씀. 각 본은 다음 본을 향해 흔들리고, 마지막 본은 앞 본의 끝
    // 위치만 줌 (스스로 흔들리지 않음)
    std::vector<int> joints;
    std::vector<int> colliders;  // Model::springColliders 인덱스
};

// 같은 머티리얼로 그리는 인덱스 구간
// "모든 재질" 외곽선에서 뺄 이유 (OutlineHints.h). None이면 그림
enum class OutlineSkip : std::uint8_t { None, EyeBone, Name, Flat };

struct Primitive {
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;
    int material = -1;  // Model::materials 인덱스, 없으면 -1 (기본 흰색)
    OutlineSkip outlineSkip = OutlineSkip::None;  // 로더가 markOutlineSkips로 채움
};

struct Bounds {
    core::Vec3 min;
    core::Vec3 max;

    [[nodiscard]] constexpr core::Vec3 size() const noexcept { return max - min; }
};

// 애니메이션이 쓰는 표정 (ADR-0010). 형식마다 다른 이름을 여기로 모읍니다:
//   VRM 1.0 blink/happy/surprised, VRM 0.x blink/joy, MMD まばたき/笑い/びっくり
// 시선(Look*)은 VRM만: 1.0 lookLeft/lookRight/lookUp/lookDown, 0.x
// lookleft/lookright/lookup/lookdown. 왼쪽·오른쪽은 캐릭터 기준 (왼쪽 = 모델 +X)
enum class Expression : std::uint8_t {
    Blink,
    Happy,
    Surprised,
    LookLeft,
    LookRight,
    LookUp,
    LookDown,
    Count
};

// 표정 하나 = 정점 위치 오프셋의 희소 목록 (가중치 1일 때의 변위, 모델 공간)
struct Morph {
    std::vector<std::uint32_t> vertices;
    std::vector<core::Vec3> deltas;

    void add(std::uint32_t vertex, core::Vec3 delta) {
        vertices.push_back(vertex);
        deltas.push_back(delta);
    }
};

// 메시 노드의 모프 타깃 하나 (일반 glTF만, ADR-0015). 애니메이션의 weights 채널이 노드 이름과
// 타깃 번호로 가리킴 (예: 입 모양 메시마다 있는 "숨기기" 타깃)
struct NamedMorph {
    std::string name;        // 메시가 달린 노드 이름
    std::size_t target = 0;  // 그 메시의 모프 타깃 번호
    Morph morph;
    // 클립이 가중치를 주지 않을 때 쓰는 값: 파일 안 첫 애니메이션의 첫 키, 없으면 0
    float defaultWeight = 0.0f;
};

enum class VrmVersion : std::uint8_t { None, V0, V1 };  // None = VRM 확장 없는 일반 glTF

enum class ModelFormat : std::uint8_t { Unknown, Gltf, Pmx, Fbx };  // Gltf = glTF/GLB/VRM

// 모델 정보 (FR-23). 메뉴에 이름·작가·라이선스를 보여 이용 조건을 확인할 수 있게 함. 모두 UTF-8,
// 없으면 빈 문자열 (VRM: meta, PMX: 모델 이름, FBX·일반 glTF: 없음)
struct ModelMeta {
    std::string name;
    std::string author;
    std::string license;
};

struct Model {
    ModelFormat format = ModelFormat::Unknown;
    VrmVersion version = VrmVersion::None;
    ModelMeta meta;
    std::vector<Vertex> vertices;  // 바인드 포즈를 적용한 모델 공간 좌표
    std::vector<std::uint32_t> indices;
    std::vector<Primitive> primitives;
    std::vector<Material> materials;
    std::vector<Texture> textures;
    std::vector<Bone> bones;
    std::array<Morph, static_cast<std::size_t>(Expression::Count)> expressions;
    // VRM이 시선을 눈 본이 아니라 표정으로 움직이라고 지정 (1.0 lookAt.type "expression",
    // 0.x firstPerson.lookAtTypeName "BlendShape"). 그러면 눈 본이 있어도 돌리지 않음
    bool lookAtExpressions = false;
    std::vector<NamedMorph> morphs;  // 애니메이션이 가중치를 바꾸는 모프 (일반 glTF만)
    std::vector<SpringGroup> springGroups;  // 비어 있으면 흔들림 없음 (VRM만 읽음)
    std::vector<SpringCollider> springColliders;
    Bounds bounds;
    // 소품 메시 이름 (VRM이 아닌 glTF에서 몸 밖의 뼈에만 붙은 총·공 등, ADR-0015). 재생 중인
    // 클립이 그 뼈를 움직일 때만 보이고, 크기·바닥 계산에는 넣지 않음
    std::vector<std::string> props;
    std::vector<int> propBones;       // 소품 메시가 붙은 본 (bones 인덱스)
    std::size_t propVertexCount = 0;  // 소품 정점 수. vertices의 맨 뒤에 모여 있음

    // 소품을 뺀 몸의 정점
    [[nodiscard]] std::span<const Vertex> bodyVertices() const noexcept {
        return std::span<const Vertex>(vertices).first(vertices.size() -
                                                       std::min(propVertexCount, vertices.size()));
    }

    [[nodiscard]] const Morph& expression(Expression e) const noexcept {
        return expressions[static_cast<std::size_t>(e)];
    }
    [[nodiscard]] Morph& expression(Expression e) noexcept {
        return expressions[static_cast<std::size_t>(e)];
    }

    // 휴머노이드 본의 인덱스, 없으면 -1
    [[nodiscard]] int findBone(HumanBone human) const noexcept {
        for (std::size_t i = 0; i < bones.size(); ++i) {
            if (bones[i].human == human) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }
};

// 정점에서 경계 상자를 계산합니다 (각 로더가 마지막에 호출)
[[nodiscard]] Bounds computeBounds(std::span<const Vertex> vertices);

// (본, 가중치) 후보들 중 큰 것부터 최대 4개를 골라 합이 1이 되도록 정규화해 정점에 기록합니다.
// 같은 본이 여러 번 나오면 합칩니다. 가중치 합이 0이면 정점은 움직이지 않음
void setSkinWeights(Vertex& vertex, std::span<const std::pair<int, float>> influences);

}  // namespace deskpet::model
