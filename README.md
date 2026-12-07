<div align="center">

<h1>TinyDeskPet</h1>

<p><b>바탕화면 위에서 걷고, 매달리고, 바라보는 가볍고 빠른 3D 데스크톱 컴패니언</b><br>
게임 엔진 없이 C++20 · Direct3D 11 · DirectComposition으로 직접 구현합니다.</p>

[![CodeQL](https://github.com/ChoHye0N/TinyDeskPet/actions/workflows/codeql.yml/badge.svg)](https://github.com/ChoHye0N/TinyDeskPet/actions/workflows/codeql.yml)
[![Release](https://img.shields.io/github/v/release/ChoHye0N/TinyDeskPet)](https://github.com/ChoHye0N/TinyDeskPet/releases)
[![License](https://img.shields.io/github/license/ChoHye0N/TinyDeskPet)](LICENSE)
![Platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011%20x64-blue)

[특징](#특징) · [빠른 시작](#빠른-시작) · [조작](#조작) · [구조](#구조) · [문서](#문서) · [내려받기](https://github.com/ChoHye0N/TinyDeskPet/releases/latest)

</div>

> 현재 단계: **1.x — 계획한 마일스톤(M0~M6) 완료** — VRM·PMX·FBX 모델을 애니메이션·모션 파일로 움직이고, 툰 셰이딩·외곽선·머리카락 흔들림·커서 바라보기·설정 창까지 들어 있습니다. 남은 선택 과제는 [로드맵](docs/06-roadmap/ROADMAP.md)을, 버전별 변경은 [CHANGELOG](CHANGELOG.md)를 보세요.

## 특징

<table>
<tr>
<td width="33%" valign="top">

**🧍 모델**

VRM · glTF · PMX · FBX를 하나의 모델 표현으로 읽습니다.

</td>
<td width="33%" valign="top">

**🏃 모션**

VRMA · VMD · FBX 모션을 모델 자세에 맞춰 리타기팅해 재생합니다.

</td>
<td width="33%" valign="top">

**🎨 툰 렌더링**

MToon 셰이딩, 외곽선, MSAA, 선형 색공간.

</td>
</tr>
<tr>
<td valign="top">

**🪟 투명 오버레이**

항상 위에 뜨고, 캐릭터가 아닌 픽셀은 클릭이 아래 창으로 갑니다.

</td>
<td valign="top">

**👀 살아 있는 반응**

커서를 바라보고, 머리카락과 옷이 흔들리고, 다른 창 위를 걷습니다.

</td>
<td valign="top">

**⚙️ 설정 창**

모델·동작·그래픽을 바꾸면 바로 적용되고 저장됩니다.

</td>
</tr>
</table>

<details>
<summary><b>특징 자세히 보기</b></summary>

- **투명 배경 + 항상 위 + 픽셀 단위 클릭 통과** — DirectComposition으로 GPU 안에서 합성 ([ADR-0001](docs/02-architecture/adr/0001-directcomposition-for-transparency.md)). 작업 영역 전체를 덮는 오버레이 안에서 캐릭터가 움직이고, 캐릭터가 아닌 픽셀은 클릭이 아래 창으로 감 ([ADR-0011](docs/02-architecture/adr/0011-fullscreen-overlay.md))
- **VRM · glTF · PMX · FBX 모델** — 형식별 로더를 하나의 모델 표현으로 통일 ([ADR-0009](docs/02-architecture/adr/0009-multiple-model-formats.md)). VRM이 아닌 glTF도 본 이름으로 휴머노이드 매핑
- **코드로 만든 애니메이션** — 대기·걷기·매달림·공중·착지 자세, GPU 스키닝, 표정, 상태 전환 slerp 보간 ([ADR-0010](docs/02-architecture/adr/0010-procedural-animation.md))
- **모션 파일** — 대기·걷기·매달림·공중 동작마다 VRMA, VMD(MMD), FBX(Mixamo·3ds Max Biped) 모션을 지정해 재생. 모델의 기본 자세(T/A포즈)에 맞춰 리타기팅 ([ADR-0013](docs/02-architecture/adr/0013-motion-clip-retargeting.md)). 손가락, 엉덩이 높이, 이름이 같은 머리카락·꼬리 등의 키도 재생하고 시작 동작 뒤 반복 구간을 지정 ([ADR-0014](docs/02-architecture/adr/0014-motion-clip-extensions.md)). 애니메이션이 여럿 든 glTF·FBX는 `파일#이름`으로 골라 씀 ([ADR-0015](docs/02-architecture/adr/0015-plain-gltf-humanoid-and-clip-selection.md))
- **렌더링** — MToon 툰 셰이딩(그림자 색·텍스처, 림, MatCap, 발광)과 선형 색공간 ([ADR-0012](docs/02-architecture/adr/0012-mtoon-linear-color.md)), MSAA, 반전 헐 외곽선 (모델의 MToon·PMX 에지 설정 사용)
- **커서 바라보기** — 커서가 가까이 오면 목·머리·눈을 나눠 돌려 바라봄 (각도 제한, 부드럽게 따라감)
- **머리카락·옷 흔들림** — VRM SpringBone. 끌거나 걸으면 관성으로 날리고 다리·팔 충돌체를 피함
- **다른 창 위를 걷기** — 창 제목 표시줄 위에 착지하고 걷다가, 끝을 넘거나 창이 닫히면 떨어짐
- **드래그 · 던지기 · 낙하 · 점프 · 걷기** — 고정 시간 간격 물리 ([ADR-0004](docs/02-architecture/adr/0004-fixed-timestep-update.md)), 드래그 중에도 애니메이션 유지 ([ADR-0003](docs/02-architecture/adr/0003-manual-window-drag.md))
- **모델 열기 · 모델 정보** — 메뉴에서 다른 모델을 열면 작업 스레드에서 읽어 화면이 멈추지 않음. 이름·작가·라이선스를 메뉴에 표시
- **설정 창** — 우클릭 메뉴의 "설정…"에서 동작 클립(모델 파일 안 애니메이션)·반복 구간·크기·걷기·항상 위, 그래픽(수직 동기화·안티에일리어싱·외곽선), 고급(중력·점프·걷기 속도)을 바꾸면 바로 적용·저장. Dear ImGui에 테마를 입혀 약 0.5MB만 늘어남 ([ADR-0016](docs/02-architecture/adr/0016-imgui-settings-window.md))
- **크기 조절 · 트레이 아이콘 · 고 DPI · 위치/크기 기억**
- **GPU 디바이스 손실 자동 복구** — 드라이버가 리셋되어도 펫이 사라지지 않음
- **테스트 가능한 구조** — 창·렌더러를 인터페이스로 분리해 로직을 Linux CI에서도 테스트 ([ADR-0002](docs/02-architecture/adr/0002-platform-renderer-abstraction.md))
- **CI/CD** — 포맷·정적 분석·새니타이저·CodeQL 검사, 태그 푸시만으로 릴리스 자동 배포

</details>

## 구조

```mermaid
flowchart LR
    Main["main_win32"] --> App["app<br/>메인 루프"]
    App --> Char["character<br/>상태·물리"]
    App --> Anim["anim<br/>자세·표정"]
    App --> Ui["ui<br/>설정 창"]
    Anim --> Model["model<br/>VRM·PMX·FBX"]
    App --> IW["IWindow"] -.- W32["Win32Window"]
    App --> IR["IRenderer"] -.- D3D["D3D11Renderer<br/>+ DirectComposition"]
    Char --> Core["core"]
    Ui --> Core
    Model --> Core
```

자세한 내용은 [아키텍처 설계서](docs/02-architecture/SAD.md)를 보세요.

## 빠른 시작

### 요구 사항

| 도구 | 버전 |
|---|---|
| Windows | 10 (1903 이상) / 11, x64 |
| Visual Studio | 2022 이상, "C++를 사용한 데스크톱 개발" 워크로드 (CMake·Ninja 포함), 언어 팩 영어 |
| Python | 3.10 이상 (개발 도구 스크립트용, 선택) |

### Visual Studio에서

1. Visual Studio → **폴더 열기** → 이 저장소 폴더 선택
2. 상단 구성 목록에서 **Windows x64 (MSVC)** 선택 (`CMakePresets.json`을 자동 인식)
3. 시작 항목에서 **TinyDeskPet.exe** 선택 → F5

### 명령줄에서

반드시 **x64 Native Tools Command Prompt for VS**에서 (일반 Developer Command Prompt는 32비트라 configure가 멈춤):

```bat
cmake --workflow --preset windows-release
```

구성 → 빌드 → 테스트 → zip 패키지까지 한 번에 실행됩니다. 결과물:

- 실행 파일: `build\windows-msvc\bin\Release\TinyDeskPet.exe`
- 배포 zip: `build\windows-msvc\package\TinyDeskPet-<버전>-win64.zip`

모델 파일은 저장소에 없습니다. `assets/models/`에 넣고 `deskpet.ini`의 `[model] path`로 지정하세요 ([assets/README.md](assets/README.md)). 그 밖의 빌드 방법과 문제 해결은 [기여 가이드](CONTRIBUTING.md)를 보세요.

### 조작

| 동작 | 결과 |
|---|---|
| 캐릭터를 끌기 | 이동 (빠르게 놓으면 던지기) |
| 공중에서 놓기 | 바닥(작업 표시줄 위)으로 낙하 |
| 더블클릭 | 상호작용 (기본: 점프, 설정 창 동작 탭에서 클립을 고르면 그 동작을 한 번 재생) |
| 우클릭 / 트레이 아이콘 | 메뉴 (설정… / 위치 초기화 / 숨기기 / 종료). 크기·모델·동작은 설정 창에서 |

설정은 실행 파일 옆의 [`deskpet.ini`](config/deskpet.ini)에서 바꿀 수 있습니다.

## 폴더 구조

<details>
<summary><b>폴더 트리 펼치기</b></summary>

```text
TinyDeskPet/
├── .github/            CI/CD 워크플로, Dependabot, PR·이슈 템플릿
├── .githooks/          pre-commit 훅 (포맷 검사)
├── assets/             캐릭터 모델 (커밋하지 않음)
├── cmake/              CMake 모듈 (컴파일 옵션, 버전, 패키징)
├── config/             기본 설정 파일 deskpet.ini
├── docs/               설계 문서 ← 여기부터 읽으세요
├── prototypes/         기술 검증용 스파이크 코드 (빌드 제외)
├── scripts/            개발 도구 (포맷, 정적 분석, 버전, 릴리스 노트)
├── src/
│   ├── core/           [플랫폼 독립] 로그, 설정, 시간, 수학, 이벤트
│   ├── model/          [플랫폼 독립] VRM·glTF·PMX·FBX 모델, VRMA·VMD·FBX 모션 로더
│   ├── anim/           [플랫폼 독립] 스켈레톤, 코드 애니메이션, 모션 재생, SpringBone
│   ├── character/      [플랫폼 독립] 캐릭터 상태 머신·물리
│   ├── ui/             [플랫폼 독립] 설정 창 (Dear ImGui)
│   ├── platform/       창 인터페이스 + win32/ 구현
│   ├── renderer/       렌더러 인터페이스 + d3d11/ 구현
│   └── app/            [플랫폼 독립] 메인 루프 + Windows 진입점
├── tests/              단위 테스트 (GoogleTest)
├── CMakeLists.txt
├── CMakePresets.json   빌드 프리셋 (로컬·CI 공용)
└── VERSION             버전의 단일 원천
```

</details>

## 문서

| 문서 | 내용 |
|---|---|
| [문서 센터](docs/README.md) | 전체 목록과 읽는 순서 |
| [요구사항 명세서](docs/01-requirements/SRS.md) | 무엇을 만드는가 |
| [아키텍처 설계서](docs/02-architecture/SAD.md) | 어떤 구조로 만드는가 |
| [상세 설계](docs/03-detailed-design/README.md) | 모듈별 인터페이스와 동작 |
| [ADR](docs/02-architecture/adr/README.md) | 주요 결정과 이유 |
| [CI/CD 구현](docs/05-devops/ci-cd-implementation.md) | 자동화 파이프라인 |
| [로드맵](docs/06-roadmap/ROADMAP.md) | 진행 상황과 다음 과제 |
| [학습 노트](docs/07-learning/LEARNING-NOTES.md) | 사용한 기술, 버그와 해결 |
| [기여 가이드](CONTRIBUTING.md) | 빌드, 브랜치·커밋·PR, 릴리스, 문제 해결 |

## 라이선스

[MIT](LICENSE). 실행 파일에 든 외부 라이브러리(Dear ImGui, cgltf, ufbx, stb)의 저작권 고지는 [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt)에 있고, 배포 zip에도 들어 있습니다.

사용자가 넣는 3D 모델·모션 파일은 이 라이선스와 무관하며, 각 제작자가 정한 이용 조건(VRM 라이선스 메타데이터, 배포 페이지의 약관 등)을 따릅니다. 이 저장소에는 모델 파일을 넣지 않습니다.
