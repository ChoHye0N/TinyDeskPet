#include "model/GltfBuilder.h"
#include "model/Motion.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using deskpet::core::Quat;
using deskpet::core::Vec3;
using deskpet::model::HumanBone;
using deskpet::model::loadMotionFromMemory;
using deskpet::model::MotionClip;
using deskpet::model::MotionFormat;
using deskpet::model::MotionLoadResult;
using deskpet::test::GltfBuilder;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

float radians(float degrees) {
    return degrees * kPi / 180.0f;
}

// 같은 회전인지 (q와 −q는 같은 회전)
void expectSameRotation(const Quat& actual, const Quat& expected, float tolerance = 1e-3f) {
    const float d = std::abs(actual.x * expected.x + actual.y * expected.y + actual.z * expected.z +
                             actual.w * expected.w);
    EXPECT_NEAR(d, 1.0f, tolerance) << "actual (" << actual.x << ", " << actual.y << ", "
                                    << actual.z << ", " << actual.w << ")";
}

MotionLoadResult load(std::span<const std::uint8_t> bytes, std::string_view extension = {}) {
    return loadMotionFromMemory(bytes, extension);
}

MotionLoadResult loadText(std::string_view text, std::string_view extension = {}) {
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(text.data());
    return load(std::span(bytes, text.size()), extension);
}

// ---------------------------------------------------------------------------
// VMD 바이너리 작성 (MMD 좌표: 왼손, 정면 −Z, 본 이름은 Shift-JIS)
// ---------------------------------------------------------------------------

// Shift-JIS 본 이름
constexpr std::string_view kUpperBody = "\x8F\xE3\x94\xBC\x90\x67";          // 上半身
constexpr std::string_view kHead = "\x93\xAA";                               // 頭
constexpr std::string_view kLeftArm = "\x8D\xB6\x98\x72";                    // 左腕
constexpr std::string_view kLeftLeg = "\x8D\xB6\x91\xAB";                    // 左足
constexpr std::string_view kLeftLegIk = "\x8D\xB6\x91\xAB\x82\x68\x82\x6A";  // 左足ＩＫ

struct VmdKey {
    std::string_view name;
    std::uint32_t frame = 0;
    Vec3 position;
    Quat rotation;
};

class VmdBuilder {
public:
    explicit VmdBuilder(std::string_view magic = "Vocaloid Motion Data 0002") {
        text(magic, 30);
        text("model", 20);
    }

    std::vector<std::uint8_t> build(const std::vector<VmdKey>& keys) {
        u32(static_cast<std::uint32_t>(keys.size()));
        for (const VmdKey& key : keys) {
            text(key.name, 15);
            u32(key.frame);
            f32(key.position.x);
            f32(key.position.y);
            f32(key.position.z);
            f32(key.rotation.x);
            f32(key.rotation.y);
            f32(key.rotation.z);
            f32(key.rotation.w);
            // 보간 64바이트: 직선 베지어 (x1 = y1 = 20, x2 = y2 = 107)를 X·Y·Z·회전 모두에
            for (int i = 0; i < 64; ++i) {
                const int row = (i % 16) / 4;
                bytes_.push_back(static_cast<std::uint8_t>(row < 2 ? 20 : 107));
            }
        }
        u32(0);  // 표정 키 수
        return bytes_;
    }

private:
    void text(std::string_view s, std::size_t size) {
        for (std::size_t i = 0; i < size; ++i) {
            bytes_.push_back(i < s.size() ? static_cast<std::uint8_t>(s[i]) : std::uint8_t{0});
        }
    }
    void u32(std::uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            bytes_.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        }
    }
    void f32(float f) {
        std::uint32_t v = 0;
        std::memcpy(&v, &f, sizeof v);
        u32(v);
    }

    std::vector<std::uint8_t> bytes_;
};

// MMD 좌표의 회전 (축은 MMD 좌표)
Quat mmd(Vec3 axis, float degrees) {
    return Quat::axisAngle(axis, radians(degrees));
}

}  // namespace

TEST(MotionLoader, DetectsFormatByMagic) {
    using deskpet::model::detectMotionFormat;
    const std::vector<std::uint8_t> vmd = VmdBuilder().build({});
    EXPECT_EQ(detectMotionFormat(vmd), MotionFormat::Vmd);
    const std::string_view glb = "glTF\x02\x00\x00\x00";
    EXPECT_EQ(detectMotionFormat(
                  std::span(reinterpret_cast<const std::uint8_t*>(glb.data()), glb.size())),
              MotionFormat::Vrma);
    const std::string_view fbx = "Kaydara FBX Binary  ";
    EXPECT_EQ(detectMotionFormat(
                  std::span(reinterpret_cast<const std::uint8_t*>(fbx.data()), fbx.size())),
              MotionFormat::Fbx);
}

TEST(MotionLoader, UnknownBytes_ReturnError) {
    const MotionLoadResult result = loadText("hello");
    EXPECT_FALSE(result.clip.has_value());
    EXPECT_FALSE(result.error.empty());
}

// ---------------------------------------------------------------------------
// VMD
// ---------------------------------------------------------------------------

TEST(VmdMotion, RotationKeys_AreInterpolatedAt30FpsAndConverted) {
    // 프레임 0 → 10에 左腕을 MMD Z축으로 90°. 직선 보간이면 5프레임에 45°.
    // MMD(왼손) → 공통 규약: z 반전이라 회전축 (x, y, z) → (−x, −y, z)
    const auto vmd = VmdBuilder().build({
        {kLeftArm, 0, {}, Quat{}},
        {kLeftArm, 10, {}, mmd({0.0f, 0.0f, 1.0f}, 90.0f)},
        {kHead, 10, {}, mmd({1.0f, 0.0f, 0.0f}, 30.0f)},
    });
    const MotionLoadResult result = load(vmd);
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const MotionClip& clip = *result.clip;
    EXPECT_EQ(clip.format, MotionFormat::Vmd);
    EXPECT_EQ(clip.frameCount, 11U);
    EXPECT_NEAR(clip.duration(), 10.0f / 30.0f, 1e-6f);

    const auto& arm = clip.track(HumanBone::LeftUpperArm);
    ASSERT_EQ(arm.size(), 11U);
    expectSameRotation(arm[5], Quat::axisAngle({0.0f, 0.0f, 1.0f}, radians(45.0f)));
    expectSameRotation(arm[10], Quat::axisAngle({0.0f, 0.0f, 1.0f}, radians(90.0f)));
    // 키가 하나뿐인 본은 처음부터 그 값
    expectSameRotation(clip.track(HumanBone::Head)[0],
                       Quat::axisAngle({-1.0f, 0.0f, 0.0f}, radians(30.0f)));
}

TEST(VmdMotion, ChildBones_FollowParentRotation) {
    // 上半身만 돌리면 그 아래(목·머리·팔)의 월드 델타도 같은 회전
    const auto vmd = VmdBuilder().build({{kUpperBody, 0, {}, mmd({0.0f, 1.0f, 0.0f}, 30.0f)}});
    const MotionLoadResult result = load(vmd);
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const Quat expected = Quat::axisAngle({0.0f, -1.0f, 0.0f}, radians(30.0f));
    expectSameRotation(result.clip->track(HumanBone::Spine)[0], expected);
    expectSameRotation(result.clip->track(HumanBone::Head)[0], expected);
    expectSameRotation(result.clip->track(HumanBone::LeftUpperArm)[0], expected);
    expectSameRotation(result.clip->track(HumanBone::Hips)[0], Quat{});  // 下半身은 그대로
}

TEST(VmdMotion, FingerKeys_BecomeFingerTracksFollowingTheHand) {
    // 左人指２(검지 가운데 마디)를 굽히면 그 마디와 끝 마디가 같이 돌고, 첫 마디는 손을 따라감
    constexpr std::string_view kLeftIndex2 = "\x8D\xB6\x90\x6C\x8E\x77\x82\x51";  // 左人指２
    const auto vmd = VmdBuilder().build({{kLeftIndex2, 0, {}, mmd({0.0f, 0.0f, 1.0f}, -60.0f)}});
    const MotionLoadResult result = load(vmd);
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const Quat bent = Quat::axisAngle({0.0f, 0.0f, 1.0f}, radians(-60.0f));
    expectSameRotation(result.clip->track(HumanBone::LeftIndexIntermediate)[0], bent);
    expectSameRotation(result.clip->track(HumanBone::LeftIndexDistal)[0], bent);
    expectSameRotation(result.clip->track(HumanBone::LeftIndexProximal)[0], Quat{});
    // 손가락 마디 방향도 재서 대상 모델의 손가락 방향 차이를 보정함
    const Vec3 index =
        result.clip->restDirections[static_cast<std::size_t>(HumanBone::LeftIndexProximal)];
    EXPECT_GT(index.x, 0.5f);  // 팔과 같이 캐릭터 왼쪽으로 뻗음
}

TEST(VmdMotion, CenterKeys_MoveHipsInMmdUnits) {
    // センター를 MMD 단위로 2 내리고 앞(MMD −Z)으로 1 → 下半身도 같이. 단위는 MMD 그대로 두고 원본
    // 엉덩이 높이(下半身 11.6)와 함께 저장 (재생할 때 비율로 맞춤)
    constexpr std::string_view kCenter = "\x83\x5A\x83\x93\x83\x5E\x81\x5B";  // センター
    const MotionLoadResult result =
        load(VmdBuilder().build({{kCenter, 0, {0.0f, -2.0f, -1.0f}, Quat{}}}));
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    EXPECT_NEAR(result.clip->hipsHeight, 11.6f, 1e-4f);
    ASSERT_EQ(result.clip->hipsTranslation.size(), 1U);
    EXPECT_NEAR(result.clip->hipsTranslation[0].y, -2.0f, 1e-4f);
    EXPECT_NEAR(result.clip->hipsTranslation[0].z, 1.0f, 1e-4f);  // 공통 규약 정면 +Z
}

TEST(VmdMotion, RestDirections_AssumeMmdAPose) {
    const MotionLoadResult result = load(VmdBuilder().build({{kHead, 0, {}, Quat{}}}));
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const Vec3 arm = result.clip->restDirections[static_cast<std::size_t>(HumanBone::LeftUpperArm)];
    // 캐릭터 왼쪽(+X)으로, 수평에서 아래로 약 37°
    EXPECT_GT(arm.x, 0.0f);
    EXPECT_NEAR(std::atan2(-arm.y, arm.x) * 180.0f / kPi, 37.0f, 1.0f);
    const Vec3 leg = result.clip->restDirections[static_cast<std::size_t>(HumanBone::LeftUpperLeg)];
    EXPECT_NEAR(leg.y, -1.0f, 1e-3f);
}

TEST(VmdMotion, LegIk_BendsKneeForward) {
    // 左足ＩＫ를 2(MMD 단위)만큼 올리면 발목이 올라가며 무릎이 앞(공통 규약 +Z)으로 굽음
    const auto vmd = VmdBuilder().build({{kLeftLegIk, 0, {0.0f, 2.0f, 0.0f}, Quat{}}});
    const MotionLoadResult result = load(vmd);
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const MotionClip& clip = *result.clip;
    const auto dir = [&](HumanBone bone) {
        return clip.track(bone)[0].rotate(clip.restDirections[static_cast<std::size_t>(bone)]);
    };
    EXPECT_GT(dir(HumanBone::LeftUpperLeg).z, 0.1f);   // 허벅지는 앞으로
    EXPECT_LT(dir(HumanBone::LeftLowerLeg).z, -0.1f);  // 정강이는 뒤로 내려옴
    // 오른발은 IK 키가 없으므로 그대로
    expectSameRotation(clip.track(HumanBone::RightUpperLeg)[0], Quat{});
}

TEST(VmdMotion, WithoutIkKeys_LegsUseForwardKinematics) {
    const auto vmd = VmdBuilder().build({{kLeftLeg, 0, {}, mmd({1.0f, 0.0f, 0.0f}, 20.0f)}});
    const MotionLoadResult result = load(vmd);
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    expectSameRotation(result.clip->track(HumanBone::LeftUpperLeg)[0],
                       Quat::axisAngle({-1.0f, 0.0f, 0.0f}, radians(20.0f)));
}

TEST(VmdMotion, BadHeaderOrTruncatedData_ReturnError) {
    auto bad = VmdBuilder("Not a motion").build({});
    EXPECT_FALSE(load(bad).clip.has_value());

    auto truncated = VmdBuilder().build({{kHead, 0, {}, Quat{}}});
    truncated.resize(truncated.size() - 40);
    const MotionLoadResult result = load(truncated);
    EXPECT_FALSE(result.clip.has_value());
    EXPECT_FALSE(result.error.empty());
}

// ---------------------------------------------------------------------------
// VRMA (glTF + VRMC_vrm_animation)
// ---------------------------------------------------------------------------

namespace {

// hips(0) ─ spine(1)
//         └ leftUpperArm(2) ─ leftLowerArm(3)
// leftUpperArm을 0 → 1초에 Z축 0 → 90° (선형). hipsRestDegrees: hips의 기본 자세 Y 회전
std::string vrmaJson(GltfBuilder& b, float hipsRestDegrees = 0.0f) {
    const int times = b.addFloats({0.0f, 1.0f}, "SCALAR");
    const float s = std::sin(radians(45.0f));
    const int rotations = b.addFloats({0, 0, 0, 1, 0, 0, s, s}, "VEC4");
    const float h = radians(hipsRestDegrees) * 0.5f;
    return R"("nodes":[{"name":"hips","translation":[0,1,0],"rotation":[0,)" +
           std::to_string(std::sin(h)) + ",0," + std::to_string(std::cos(h)) +
           R"(],"children":[1,2]},)"
           R"({"name":"spine","translation":[0,0.2,0]},)"
           R"({"name":"leftUpperArm","translation":[0.2,0.3,0],"children":[3]},)"
           R"({"name":"leftLowerArm","translation":[0.3,0,0]}],)"
           R"("scenes":[{"nodes":[0]}],"scene":0,)"
           R"("animations":[{"channels":[{"sampler":0,"target":{"node":2,"path":"rotation"}}],)"
           R"("samplers":[{"input":)" +
           std::to_string(times) + R"(,"output":)" + std::to_string(rotations) +
           R"(,"interpolation":"LINEAR"}]}],)"
           R"("extensionsUsed":["VRMC_vrm_animation"],"extensions":{"VRMC_vrm_animation":{)"
           R"("specVersion":"1.0","humanoid":{"humanBones":{"hips":{"node":0},"spine":{"node":1},)"
           R"("leftUpperArm":{"node":2},"leftLowerArm":{"node":3}}}}})";
}

}  // namespace

TEST(VrmaMotion, RotationChannel_IsResampledAsWorldDelta) {
    GltfBuilder b;
    const std::string json = b.build(vrmaJson(b));
    const MotionLoadResult result = loadText(json, ".vrma");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const MotionClip& clip = *result.clip;
    EXPECT_EQ(clip.format, MotionFormat::Vrma);
    ASSERT_EQ(clip.frameCount, 31U);  // 1초 × 30fps + 1

    const Quat half = Quat::axisAngle({0.0f, 0.0f, 1.0f}, radians(45.0f));
    expectSameRotation(clip.track(HumanBone::LeftUpperArm)[15], half);
    expectSameRotation(clip.track(HumanBone::LeftLowerArm)[15], half);  // 자식도 같이 돎
    expectSameRotation(clip.track(HumanBone::Spine)[15], Quat{});
    expectSameRotation(clip.track(HumanBone::Hips)[30], Quat{});

    // 기본 자세 방향: 위팔 → 아래팔 = +X
    const Vec3 arm = clip.restDirections[static_cast<std::size_t>(HumanBone::LeftUpperArm)];
    EXPECT_NEAR(arm.x, 1.0f, 1e-5f);
}

TEST(VrmaMotion, ParentRestRotation_IsExpressedInModelAxes) {
    // hips가 기본 자세에서 Y축 90° 돌아 있으면, 위팔의 로컬 Z축 회전은 모델 공간에서 X축 회전
    GltfBuilder b;
    const std::string json = b.build(vrmaJson(b, 90.0f));
    const MotionLoadResult result = loadText(json, ".vrma");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    expectSameRotation(result.clip->track(HumanBone::LeftUpperArm)[30],
                       Quat::axisAngle({1.0f, 0.0f, 0.0f}, radians(90.0f)));
}

TEST(VrmaMotion, NonHumanoidNodes_MovingOnTheirOwn_BecomeNamedTracks) {
    // hips ─ tail(스스로 Y축 90°), skirt(가만히), leftUpperArm(Z축 90°) ─ sleeve(가만히)
    // tail만 이름 트랙. skirt·sleeve는 부모를 그대로 따라가므로 트랙이 없어도 같음
    GltfBuilder b;
    const int times = b.addFloats({0.0f, 1.0f}, "SCALAR");
    const float s = std::sin(radians(45.0f));
    const int armRotations = b.addFloats({0, 0, 0, 1, 0, 0, s, s}, "VEC4");
    const int tailRotations = b.addFloats({0, 0, 0, 1, 0, s, 0, s}, "VEC4");
    const std::string json = b.build(
        R"("nodes":[{"name":"hips","translation":[0,1,0],"children":[1,2,3]},)"
        R"({"name":"tail","translation":[0,0,-0.1]},{"name":"skirt","translation":[0,-0.1,0]},)"
        R"({"name":"leftUpperArm","translation":[0.2,0.3,0],"children":[4]},)"
        R"({"name":"sleeve","translation":[0.1,0,0]}],"scenes":[{"nodes":[0]}],"scene":0,)"
        R"("animations":[{"channels":[{"sampler":0,"target":{"node":3,"path":"rotation"}},)"
        R"({"sampler":1,"target":{"node":1,"path":"rotation"}}],"samplers":[)"
        R"({"input":)" +
        std::to_string(times) + R"(,"output":)" + std::to_string(armRotations) +
        R"(},)"
        R"({"input":)" +
        std::to_string(times) + R"(,"output":)" + std::to_string(tailRotations) +
        R"(}]}],)"
        R"("extensionsUsed":["VRMC_vrm_animation"],"extensions":{"VRMC_vrm_animation":{)"
        R"("specVersion":"1.0","humanoid":{"humanBones":{"hips":{"node":0},)"
        R"("leftUpperArm":{"node":3}}}}})");
    const MotionLoadResult result = loadText(json, ".vrma");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const auto& tracks = result.clip->boneTracks;
    ASSERT_EQ(tracks.size(), 1U);
    EXPECT_EQ(tracks[0].name, "tail");
    ASSERT_EQ(tracks[0].rotations.size(), 31U);
    expectSameRotation(tracks[0].rotations[30],
                       Quat::axisAngle({0.0f, 1.0f, 0.0f}, radians(90.0f)));
}

TEST(VrmaMotion, HipsTranslationChannel_BecomesHipsTranslation) {
    // 엉덩이를 1초 동안 높이 1 → 0.5로 (앉기). 원본 엉덩이 높이 1과 함께 저장
    GltfBuilder b;
    const int times = b.addFloats({0.0f, 1.0f}, "SCALAR");
    const int heights = b.addFloats({0, 1, 0, 0, 0.5f, 0}, "VEC3");
    const std::string json = b.build(
        R"("nodes":[{"name":"hips","translation":[0,1,0]}],"scenes":[{"nodes":[0]}],"scene":0,)"
        R"("animations":[{"channels":[{"sampler":0,"target":{"node":0,"path":"translation"}}],)"
        R"("samplers":[{"input":)" +
        std::to_string(times) + R"(,"output":)" + std::to_string(heights) +
        R"(}]}],)"
        R"("extensionsUsed":["VRMC_vrm_animation"],"extensions":{"VRMC_vrm_animation":{)"
        R"("specVersion":"1.0","humanoid":{"humanBones":{"hips":{"node":0}}}}})");
    const MotionLoadResult result = loadText(json, ".vrma");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const MotionClip& clip = *result.clip;
    EXPECT_FLOAT_EQ(clip.hipsHeight, 1.0f);
    ASSERT_EQ(clip.hipsTranslation.size(), 31U);
    EXPECT_NEAR(clip.hipsTranslation[15].y, -0.25f, 1e-5f);
    EXPECT_NEAR(clip.hipsTranslation[30].y, -0.5f, 1e-5f);
}

TEST(VrmaMotion, RotationOnly_HasNoHipsTranslation) {
    GltfBuilder b;
    const MotionLoadResult result = loadText(b.build(vrmaJson(b)), ".vrma");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    EXPECT_TRUE(result.clip->hipsTranslation.empty());
}

TEST(VrmaMotion, PlainGltfWithoutHumanoidNames_ReturnsError) {
    GltfBuilder b;
    const MotionLoadResult result = loadText(b.build(R"("nodes":[{"name":"a"}])"), ".glb");
    EXPECT_FALSE(result.clip.has_value());
    EXPECT_FALSE(result.error.empty());
}

// ---------------------------------------------------------------------------
// 일반 glTF 애니메이션 (VRMC_vrm_animation 없음, 본 이름으로 휴머노이드 매핑)
// ---------------------------------------------------------------------------

namespace {

// 3ds Max Biped 이름: Pelvis(0) ─ Spine(1)
//                              └ L UpperArm(2) ─ L Forearm(3)
// 애니메이션 "Idle"은 위팔을 그대로, "Wave"는 0 → 1초에 Z축 0 → 90°
std::string bipedJson(GltfBuilder& b) {
    const int times = b.addFloats({0.0f, 1.0f}, "SCALAR");
    const float s = std::sin(radians(45.0f));
    const int still = b.addFloats({0, 0, 0, 1, 0, 0, 0, 1}, "VEC4");
    const int wave = b.addFloats({0, 0, 0, 1, 0, 0, s, s}, "VEC4");
    const auto animation = [&](std::string_view name, int output) {
        return R"({"name":")" + std::string(name) +
               R"(","channels":[{"sampler":0,"target":{"node":2,"path":"rotation"}}],)"
               R"("samplers":[{"input":)" +
               std::to_string(times) + R"(,"output":)" + std::to_string(output) + "}]}";
    };
    return R"("nodes":[{"name":"Bip001 Pelvis","translation":[0,1,0],"children":[1,2]},)"
           R"({"name":"Bip001 Spine","translation":[0,0.2,0]},)"
           R"({"name":"Bip001 L UpperArm","translation":[0.2,0.3,0],"children":[3]},)"
           R"({"name":"Bip001 L Forearm","translation":[0.3,0,0]}],)"
           R"("scenes":[{"nodes":[0]}],"scene":0,"animations":[)" +
           animation("Idle", still) + "," + animation("Wave", wave) + "]";
}

}  // namespace

TEST(GltfMotion, NodeNames_MapToHumanBones_AndFirstAnimationIsDefault) {
    GltfBuilder b;
    const MotionLoadResult result = loadText(b.build(bipedJson(b)), ".glb");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const MotionClip& clip = *result.clip;
    EXPECT_EQ(clip.format, MotionFormat::Gltf);
    ASSERT_EQ(clip.frameCount, 31U);
    expectSameRotation(clip.track(HumanBone::LeftUpperArm)[30], Quat{});  // "Idle"
    EXPECT_FALSE(clip.track(HumanBone::Hips).empty());
    EXPECT_FALSE(clip.track(HumanBone::Spine).empty());
    EXPECT_FALSE(clip.track(HumanBone::LeftLowerArm).empty());
    const Vec3 arm = clip.restDirections[static_cast<std::size_t>(HumanBone::LeftUpperArm)];
    EXPECT_NEAR(arm.x, 1.0f, 1e-5f);
}

TEST(GltfMotion, ClipName_SelectsAnimation) {
    GltfBuilder b;
    const std::string json = b.build(bipedJson(b));
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(json.data());
    const MotionLoadResult result =
        loadMotionFromMemory(std::span(bytes, json.size()), ".glb", "Wave");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    expectSameRotation(result.clip->track(HumanBone::LeftUpperArm)[15],
                       Quat::axisAngle({0.0f, 0.0f, 1.0f}, radians(45.0f)));
}

TEST(GltfMotion, UnknownClipName_ReturnsErrorListingClips) {
    GltfBuilder b;
    const std::string json = b.build(bipedJson(b));
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(json.data());
    const MotionLoadResult result =
        loadMotionFromMemory(std::span(bytes, json.size()), ".glb", "Run");
    EXPECT_FALSE(result.clip.has_value());
    EXPECT_NE(result.error.find("Run"), std::string::npos);
    EXPECT_NE(result.error.find("Idle"), std::string::npos);
    EXPECT_NE(result.error.find("Wave"), std::string::npos);
}

TEST(GltfMotion, ScaleKeys_BecomeScaleTracks) {
    // 게임은 소품을 크기 키로 꺼냄 (공을 0.6배로). 움직이지 않아도 크기 키가 있으면 이름 트랙이
    // 되고, 기본 자세 크기에 대한 배율이 프레임마다 들어감
    GltfBuilder b;
    const int times = b.addFloats({0.0f, 1.0f}, "SCALAR");
    const int shown = b.addFloats({0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f}, "VEC3");
    const std::string json =
        b.build(R"("nodes":[{"name":"Bip001 Pelvis","translation":[0,1,0],"children":[1]},)"
                R"({"name":"bone_Ball","scale":[2,2,2]}],)"
                R"("scenes":[{"nodes":[0]}],"scene":0,"animations":[{"channels":[)"
                R"({"sampler":0,"target":{"node":1,"path":"scale"}}],"samplers":[)"
                R"({"input":)" +
                std::to_string(times) + R"(,"output":)" + std::to_string(shown) + "}]}]");
    const MotionLoadResult result = loadText(json, ".glb");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    EXPECT_TRUE(result.clip->hiddenBones.empty());
    ASSERT_EQ(result.clip->boneTracks.size(), 1U);
    const auto& track = result.clip->boneTracks[0];
    EXPECT_EQ(track.name, "bone_Ball");
    ASSERT_EQ(track.scales.size(), result.clip->frameCount);
    EXPECT_NEAR(track.scales.front(), 0.3f, 1e-5f);  // 0.6 / 기본 자세 2
    EXPECT_NEAR(track.scales.back(), 0.3f, 1e-5f);
}

TEST(GltfMotion, BonesScaledToZeroForTheWholeClip_BecomeHiddenBones) {
    // 게임은 소품(총알 등)을 크기 0.02배 키로 숨김. 클립 내내 0.1배 미만인 본만 숨김 본으로
    GltfBuilder b;
    const int times = b.addFloats({0.0f, 1.0f}, "SCALAR");
    const int tiny = b.addFloats({0.02f, 0.02f, 0.02f, 0.02f, 0.02f, 0.02f}, "VEC3");
    const int popping = b.addFloats({0.02f, 0.02f, 0.02f, 1, 1, 1}, "VEC3");
    const std::string json =
        b.build(R"("nodes":[{"name":"Bip001 Pelvis","translation":[0,1,0],"children":[1,2,3]},)"
                R"({"name":"bone_Bullet01"},{"name":"bone_Bullet02"},{"name":"Bip001 Head"}],)"
                R"("scenes":[{"nodes":[0]}],"scene":0,"animations":[{"channels":[)"
                R"({"sampler":0,"target":{"node":1,"path":"scale"}},)"
                R"({"sampler":1,"target":{"node":2,"path":"scale"}},)"
                R"({"sampler":0,"target":{"node":3,"path":"scale"}}],"samplers":[)"
                R"({"input":)" +
                std::to_string(times) + R"(,"output":)" + std::to_string(tiny) + R"(},{"input":)" +
                std::to_string(times) + R"(,"output":)" + std::to_string(popping) + "}]}]");
    const MotionLoadResult result = loadText(json, ".glb");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    // 중간에 커지는 본(재장전 때 보이는 총알)과 휴머노이드 본은 숨기지 않음
    EXPECT_EQ(result.clip->hiddenBones, (std::vector<std::string>{"bone_Bullet01"}));
}

TEST(GltfMotion, TranslationOfNamedNodes_BecomesOffsetsInModelAxes) {
    // 눈꺼풀처럼 이동 키로 움직이는 본: 로컬 이동 변화를 부모의 기본 자세 축(모델 축)으로 바꿔
    // 저장. Head는 기본 자세에서 Z축 90° 돌아 있어 로컬 −Y 이동이 모델 +X 이동
    GltfBuilder b;
    const int times = b.addFloats({0.0f, 1.0f}, "SCALAR");
    const int moves = b.addFloats({0.1f, 0, 0, 0.1f, -0.03f, 0}, "VEC3");
    const float s = std::sin(radians(45.0f));
    const std::string json =
        b.build(R"("nodes":[{"name":"Bip001 Pelvis","translation":[0,1,0],"children":[1]},)"
                R"({"name":"Bip001 Head","translation":[0,0.5,0],"rotation":[0,0,)" +
                std::to_string(s) + "," + std::to_string(s) +
                R"(],"children":[2]},{"name":"eye_L","translation":[0.1,0,0]}],)"
                R"("scenes":[{"nodes":[0]}],"scene":0,"animations":[{"channels":[)"
                R"({"sampler":0,"target":{"node":2,"path":"translation"}}],"samplers":[{"input":)" +
                std::to_string(times) + R"(,"output":)" + std::to_string(moves) + "}]}]");
    const MotionLoadResult result = loadText(json, ".glb");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const MotionClip& clip = *result.clip;
    EXPECT_FLOAT_EQ(clip.hipsHeight, 1.0f);  // 이동 크기를 대상에 맞출 기준 (엉덩이가 안 움직여도)
    ASSERT_EQ(clip.boneTracks.size(), 1U);  // 회전은 그대로여도 이동이 있으면 트랙
    const auto& eye = clip.boneTracks[0];
    EXPECT_EQ(eye.name, "eye_L");
    ASSERT_EQ(eye.offsets.size(), 31U);
    EXPECT_NEAR(eye.offsets[0].x, 0.0f, 1e-5f);
    EXPECT_NEAR(eye.offsets[30].x, 0.03f, 1e-5f);
    EXPECT_NEAR(eye.offsets[30].y, 0.0f, 1e-5f);
    expectSameRotation(eye.rotations[30], Quat{});
}

TEST(GltfMotion, TranslationOfHipsAncestors_IsOnlyInHipsTranslation) {
    // 엉덩이 위 노드(3ds Max Biped의 Bip001 등)의 이동은 엉덩이 위치 변화에 이미 들어 있음.
    // 이름 본 이동으로도 담으면 재생할 때 몸이 두 번 움직임
    GltfBuilder b;
    const int times = b.addFloats({0.0f, 1.0f}, "SCALAR");
    const int moves = b.addFloats({0, 0, 0, 0, -0.2f, 0}, "VEC3");
    const std::string json =
        b.build(R"("nodes":[{"name":"Bip001","children":[1]},)"
                R"({"name":"Bip001 Pelvis","translation":[0,1,0]}],)"
                R"("scenes":[{"nodes":[0]}],"scene":0,"animations":[{"channels":[)"
                R"({"sampler":0,"target":{"node":0,"path":"translation"}}],"samplers":[{"input":)" +
                std::to_string(times) + R"(,"output":)" + std::to_string(moves) + "}]}]");
    const MotionLoadResult result = loadText(json, ".glb");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const MotionClip& clip = *result.clip;
    ASSERT_EQ(clip.hipsTranslation.size(), 31U);
    EXPECT_NEAR(clip.hipsTranslation[30].y, -0.2f, 1e-5f);
    EXPECT_TRUE(clip.boneTracks.empty());
}

TEST(GltfMotion, WeightsChannel_BecomesWeightTracksPerTarget) {
    // 입 모양 메시 바꾸기처럼 모프 가중치를 키로 바꾸는 애니메이션 (STEP: 다음 키까지 그대로)
    GltfBuilder b;
    const int position = b.addFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3");
    const int target = b.addFloats({0, 0, -1, 0, 0, -1, 0, 0, -1}, "VEC3");
    const int times = b.addFloats({0.0f, 1.0f}, "SCALAR");
    const int weights = b.addFloats({1, 0, 0, 1}, "SCALAR");  // 키마다 타깃 2개
    const std::string json =
        b.build(R"("meshes":[{"primitives":[{"attributes":{"POSITION":)" +
                std::to_string(position) + R"(},"targets":[{"POSITION":)" + std::to_string(target) +
                R"(},{"POSITION":)" + std::to_string(target) +
                R"(}]}]}],"nodes":[{"name":"Bip001 Pelvis","translation":[0,1,0]},)"
                R"({"name":"Mouth_A","mesh":0}],"scenes":[{"nodes":[0,1]}],"scene":0,)"
                R"("animations":[{"channels":[{"sampler":0,"target":{"node":1,"path":"weights"}}],)"
                R"("samplers":[{"input":)" +
                std::to_string(times) + R"(,"output":)" + std::to_string(weights) +
                R"(,"interpolation":"STEP"}]}])");
    const MotionLoadResult result = loadText(json, ".glb");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const auto& tracks = result.clip->weightTracks;
    ASSERT_EQ(tracks.size(), 2U);
    EXPECT_EQ(tracks[0].name, "Mouth_A");
    EXPECT_EQ(tracks[0].target, 0U);
    EXPECT_EQ(tracks[1].target, 1U);
    ASSERT_EQ(tracks[0].weights.size(), 31U);
    EXPECT_FLOAT_EQ(tracks[0].weights[15], 1.0f);  // STEP
    EXPECT_FLOAT_EQ(tracks[0].weights[30], 0.0f);
    EXPECT_FLOAT_EQ(tracks[1].weights[0], 0.0f);
    EXPECT_FLOAT_EQ(tracks[1].weights[30], 1.0f);
}

TEST(MotionLoader, FileReference_ClipNameAfterHash_SelectsAnimation) {
    GltfBuilder b;
    const std::string json = b.build(bipedJson(b));
    const auto dir = std::filesystem::temp_directory_path() / "deskpet_motion_file_test";
    std::filesystem::create_directories(dir);
    // 파일 이름 자체에 '#'이 있으면 그 파일을 그대로 읽음
    for (const char* name : {"model.glb", "model#2.glb"}) {
        std::ofstream(dir / name, std::ios::binary) << json;
    }

    const auto wave = deskpet::model::loadMotionFile(dir / "model.glb#Wave");
    ASSERT_TRUE(wave.clip.has_value()) << wave.error;
    expectSameRotation(wave.clip->track(HumanBone::LeftUpperArm)[30],
                       Quat::axisAngle({0.0f, 0.0f, 1.0f}, radians(90.0f)));
    const auto whole = deskpet::model::loadMotionFile(dir / "model#2.glb");
    ASSERT_TRUE(whole.clip.has_value()) << whole.error;
    expectSameRotation(whole.clip->track(HumanBone::LeftUpperArm)[30], Quat{});
    std::filesystem::remove_all(dir);
}

// ---------------------------------------------------------------------------
// FBX (ufbx로 애니메이션 평가)
// ---------------------------------------------------------------------------

namespace {

// Mixamo 이름의 본 2개(Hips ─ LeftArm). LeftArm의 Lcl Rotation Z: 0 → 90° (1초, 선형)
// FBX 시간 단위: 1초 = 46186158000
constexpr std::string_view kAnimatedFbx = R"(; FBX 7.4.0 project file
FBXHeaderExtension:  {
	FBXHeaderVersion: 1003
	FBXVersion: 7400
}
GlobalSettings:  {
	Version: 1000
	Properties70:  {
		P: "UpAxis", "int", "Integer", "",1
		P: "UpAxisSign", "int", "Integer", "",1
		P: "FrontAxis", "int", "Integer", "",2
		P: "FrontAxisSign", "int", "Integer", "",1
		P: "CoordAxis", "int", "Integer", "",0
		P: "CoordAxisSign", "int", "Integer", "",1
		P: "UnitScaleFactor", "double", "Number", "",1
	}
}
Objects:  {
	Model: 300, "Model::mixamorig:Hips", "LimbNode" {
		Version: 232
		Properties70:  {
			P: "Lcl Translation", "Lcl Translation", "", "A",0,100,0
		}
	}
	Model: 400, "Model::mixamorig:LeftArm", "LimbNode" {
		Version: 232
		Properties70:  {
			P: "Lcl Translation", "Lcl Translation", "", "A",20,50,0
		}
	}
	Model: 410, "Model::mixamorig:LeftForeArm", "LimbNode" {
		Version: 232
		Properties70:  {
			P: "Lcl Translation", "Lcl Translation", "", "A",30,0,0
		}
	}
	AnimationStack: 600, "AnimStack::Take 001", "" {
		Properties70:  {
			P: "LocalStop", "KTime", "Time", "",46186158000
			P: "ReferenceStop", "KTime", "Time", "",46186158000
		}
	}
	AnimationLayer: 700, "AnimLayer::BaseLayer", "" {
	}
	AnimationCurveNode: 800, "AnimCurveNode::R", "" {
		Properties70:  {
			P: "d|X", "Number", "", "A",0
			P: "d|Y", "Number", "", "A",0
			P: "d|Z", "Number", "", "A",0
		}
	}
	AnimationCurve: 900, "AnimCurve::", "" {
		Default: 0
		KeyVer: 4009
		KeyTime: *2 {
			a: 0,46186158000
		}
		KeyValueFloat: *2 {
			a: 0,90
		}
		KeyAttrFlags: *1 {
			a: 24836
		}
		KeyAttrDataFloat: *4 {
			a: 0,0,218434821,0
		}
		KeyAttrRefCount: *1 {
			a: 2
		}
	}
}
Connections:  {
	C: "OO",300,0
	C: "OO",400,300
	C: "OO",410,400
	C: "OO",700,600
	C: "OO",800,700
	C: "OP",800,400, "Lcl Rotation"
	C: "OP",900,800, "d|Z"
}
)";

}  // namespace

TEST(FbxMotion, AnimatedRotation_IsResampledAsWorldDelta) {
    const MotionLoadResult result = loadText(kAnimatedFbx, ".fbx");
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    const MotionClip& clip = *result.clip;
    EXPECT_EQ(clip.format, MotionFormat::Fbx);
    ASSERT_EQ(clip.frameCount, 31U);
    const Quat half = Quat::axisAngle({0.0f, 0.0f, 1.0f}, radians(45.0f));
    expectSameRotation(clip.track(HumanBone::LeftUpperArm)[15], half);
    expectSameRotation(clip.track(HumanBone::LeftLowerArm)[15], half);
    expectSameRotation(clip.track(HumanBone::Hips)[15], Quat{});
    const Vec3 arm = clip.restDirections[static_cast<std::size_t>(HumanBone::LeftUpperArm)];
    EXPECT_NEAR(arm.x, 1.0f, 1e-4f);
}

TEST(MotionLoader, ListClips_NamesAnimationsInsideTheFile) {
    // 설정 창에서 모델 파일 안의 애니메이션을 고르는 목록 (ADR-0016)
    using deskpet::model::listMotionClipsFromMemory;
    GltfBuilder b;
    const std::string json = b.build(bipedJson(b));
    const auto* gltf = reinterpret_cast<const std::uint8_t*>(json.data());
    EXPECT_EQ(listMotionClipsFromMemory(std::span(gltf, json.size()), ".glb"),
              (std::vector<std::string>{"Idle", "Wave"}));
    const auto* fbx = reinterpret_cast<const std::uint8_t*>(kAnimatedFbx.data());
    EXPECT_EQ(listMotionClipsFromMemory(std::span(fbx, kAnimatedFbx.size()), ".fbx"),
              (std::vector<std::string>{"Take 001"}));
    // VMD(모션 하나)·모델 전용 형식·알 수 없는 바이트는 고를 것이 없음
    const auto vmd = VmdBuilder().build({{kHead, 0, {}, Quat{}}});
    EXPECT_TRUE(listMotionClipsFromMemory(vmd, ".vmd").empty());
    const std::string_view junk = "hello";
    EXPECT_TRUE(listMotionClipsFromMemory(
                    std::span(reinterpret_cast<const std::uint8_t*>(junk.data()), junk.size()))
                    .empty());
}

TEST(FbxMotion, ClipName_SelectsAnimationStackByName) {
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(kAnimatedFbx.data());
    const std::span span(bytes, kAnimatedFbx.size());
    const MotionLoadResult found = loadMotionFromMemory(span, ".fbx", "Take 001");
    ASSERT_TRUE(found.clip.has_value()) << found.error;
    EXPECT_EQ(found.clip->frameCount, 31U);
    const MotionLoadResult missing = loadMotionFromMemory(span, ".fbx", "Run");
    EXPECT_FALSE(missing.clip.has_value());
    EXPECT_NE(missing.error.find("Take 001"), std::string::npos);
}

TEST(FbxMotion, FileWithoutAnimation_ReturnsError) {
    constexpr std::string_view kStatic = R"(; FBX 7.4.0 project file
FBXHeaderExtension:  {
	FBXHeaderVersion: 1003
	FBXVersion: 7400
}
Objects:  {
	Model: 300, "Model::mixamorig:Hips", "LimbNode" {
		Version: 232
	}
}
Connections:  {
	C: "OO",300,0
}
)";
    const MotionLoadResult result = loadText(kStatic, ".fbx");
    EXPECT_FALSE(result.clip.has_value());
    EXPECT_FALSE(result.error.empty());
}

TEST(VmdMotion, ClipName_ReturnsError) {
    // VMD는 파일 하나에 모션 하나라 이름으로 고를 수 없음 (잘못된 설정을 조용히 넘기지 않음)
    const auto vmd = VmdBuilder().build({{kHead, 0, {}, Quat{}}});
    const MotionLoadResult result = loadMotionFromMemory(vmd, ".vmd", "Idle");
    EXPECT_FALSE(result.clip.has_value());
    EXPECT_FALSE(result.error.empty());
}

TEST(VmdMotion, DuplicateFrameKeys_LastInFileWins) {
    const auto vmd = VmdBuilder().build({
        {kHead, 0, {}, mmd({1.0f, 0.0f, 0.0f}, 10.0f)},
        {kHead, 0, {}, mmd({1.0f, 0.0f, 0.0f}, 40.0f)},
    });
    const MotionLoadResult result = load(vmd);
    ASSERT_TRUE(result.clip.has_value()) << result.error;
    expectSameRotation(result.clip->track(HumanBone::Head)[0],
                       Quat::axisAngle({-1.0f, 0.0f, 0.0f}, radians(40.0f)));
}
