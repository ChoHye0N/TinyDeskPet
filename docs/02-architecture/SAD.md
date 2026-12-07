# 소프트웨어 아키텍처 설계서 (SAD)

| 항목 | 내용 |
|---|---|
| 문서 ID | DP-SAD-001 |
| 버전 | 0.6.0 |
| 상태 | 승인 (1.4.0 기준) |
| 관련 문서 | [SRS](../01-requirements/SRS.md), [ADR 목록](adr/README.md), [상세 설계](../03-detailed-design/README.md) |

### 변경 이력

| 버전 | 날짜 | 내용 |
|---|---|---|
| 0.1.0 | 2026-10-01 | 최초 작성 |
| 0.2.0 | 2026-10-01 | `model` 모듈 추가, MeshPass (ADR-0008) |
| 0.3.0 | 2026-10-01 | M1: 던지기·경계·걷기, 트레이, 단일 인스턴스, DPI, Present 생략, 위치 저장. DEBT-01·02 해소 |
| 0.4.0 | 2026-10-01 | `model` 다중 형식(VRM/glTF, PMX, FBX)과 휴머노이드 본 통일 (ADR-0009) |
| 0.5.0 | 2026-10-01 | `anim` 모듈: 코드로 계산하는 휴머노이드 동작, GPU 스키닝, 표정 (ADR-0010) |
| 0.6.0 | 2026-12-07 | 1.4.0 기준으로 갱신: 화면 전체 오버레이(ADR-0011), 작업 스레드 모델 로딩, `ui` 모듈(ADR-0016), 렌더 패스(3D 영역·MSAA·실루엣 외곽선·ImGui), 빌드 타깃 그래프, ADR 0008~0017 |

---

## 1. 목적

이 문서는 TinyDeskPet의 **전체 구조**와 그 구조를 선택한 **이유**를 설명합니다. 개별 클래스의 함수 명세는 [상세 설계](../03-detailed-design/README.md)를 참고하세요.

## 2. 아키텍처 목표

품질 속성을 우선순위 순으로 정리했습니다. 설계가 충돌할 때 위쪽 목표를 따릅니다.

| 순위 | 품질 속성 | 의미 | 이를 위한 결정 |
|---|---|---|---|
| 1 | 성능 | 상주 프로그램이므로 CPU·메모리를 거의 쓰지 않아야 함 | DirectComposition 합성, 3D·MSAA는 캐릭터 영역 크기로만 그림, 장면이 같으면 Present 생략, VSync 동기화 |
| 2 | 테스트 용이성 | 그래픽·OS 없이 로직을 검증할 수 있어야 함 | 플랫폼/렌더러를 인터페이스로 분리하고 의존성 주입 |
| 3 | 이식성 | 나중에 macOS(Metal) 백엔드를 추가할 수 있어야 함 | 플랫폼 독립 모듈은 Win32 헤더 금지 |
| 4 | 확장성 | 플레이스홀더 → VRM 3D로 바꿀 때 상위 코드 변경 최소화 | 렌더 패스 구조, 렌더러는 `RenderScene` 데이터만 받음 |
| 5 | 학습 가치 | DirectX 파이프라인을 직접 다룸 | 엔진 미사용 (설정 창만 Dear ImGui, ADR-0016) |

## 3. 시스템 컨텍스트

TinyDeskPet과 외부 요소의 관계입니다 (C4 모델 Level 1).

```mermaid
flowchart LR
    User(["사용자"])
    subgraph PC["사용자 PC (Windows 10/11)"]
        TinyDeskPet["TinyDeskPet.exe"]
        DWM["Desktop Window Manager<br/>(화면 합성)"]
        GPU["GPU 드라이버<br/>(D3D11)"]
        FS[("실행 파일 폴더<br/>deskpet.ini · 모델 파일")]
    end
    User -- "마우스 입력" --> TinyDeskPet
    TinyDeskPet -- "창 메시지 수신 / 창 이동" --> DWM
    TinyDeskPet -- "그리기 명령" --> GPU
    GPU -- "스왑체인 버퍼" --> DWM
    DWM -- "합성된 화면" --> User
    TinyDeskPet -- "설정·모델 읽기" --> FS
```

## 4. 논리 구조: 레이어와 모듈

### 4.1 레이어 다이어그램

```mermaid
flowchart TB
    subgraph L4["엔트리 포인트 (Windows 전용)"]
        Main["main_win32.cpp<br/>객체 조립 · 설정 로드"]
    end
    subgraph L3["애플리케이션 (플랫폼 독립)"]
        App["app<br/>Application · 메인 루프"]
    end
    subgraph L2["도메인 (플랫폼 독립)"]
        Char["character<br/>상태 머신 · 물리 · 포즈"]
        Ui["ui<br/>설정 창 (Dear ImGui)"]
    end
    subgraph L1A["플랫폼 추상화"]
        PApi["platform API<br/>IWindow"]
        RApi["renderer API<br/>IRenderer · RenderScene"]
    end
    subgraph L1B["플랫폼 구현 (Windows 전용)"]
        Win32["platform/win32<br/>Win32Window"]
        D3D["renderer/d3d11<br/>D3D11Renderer · 렌더 패스"]
    end
    subgraph L0["기반 (플랫폼 독립)"]
        Core["core<br/>Log · Config · Clock · Math · Events"]
        Model["model<br/>VRM·glTF / PMX / FBX 로더"]
        Anim["anim<br/>뼈대 FK · 코드 동작"]
    end

    Main --> App
    Main --> Win32
    Main --> D3D
    App --> Char
    App --> Ui
    Ui --> Core
    D3D -. "ImGui 백엔드" .-> Ui
    App --> PApi
    App --> RApi
    Win32 -. 구현 .-> PApi
    D3D -. 구현 .-> RApi
    Char --> Core
    PApi --> Core
    RApi --> Core
    RApi --> Model
    App --> Model
    App --> Anim
    Anim --> Model
    Model --> Core
    App --> Core
```

### 4.2 의존성 규칙

| 규칙 | 설명 | 강제 방법 |
|---|---|---|
| R1 | 화살표 방향으로만 의존한다. 하위 레이어는 상위를 모른다 | CMake 타깃 링크 관계 |
| R2 | `core`, `model`, `anim`, `character`, `ui`, `app`은 `<windows.h>`나 DirectX 헤더를 include 하지 않는다 | Linux CI 빌드가 실패하므로 자동 검출 |
| R3 | `character`는 렌더러를 모른다. 렌더러도 `character`를 모른다. 둘 사이 변환은 `app`이 한다 | 타깃 링크 관계 |
| R4 | 구체 클래스(`Win32Window`, `D3D11Renderer`)를 아는 곳은 `main_win32.cpp` 하나뿐이다 | 코드 리뷰 |

> **왜 R3인가?** 캐릭터 로직(도메인)은 "어디에 있고 어떤 자세인가"만 알면 되고, "어떻게 그리는가"는 렌더러의 일입니다. 둘을 분리하면 플레이스홀더에서 VRM으로 렌더러를 바꿔도 캐릭터 로직과 그 테스트는 그대로 둘 수 있습니다.

### 4.3 모듈 책임

| 모듈 | 책임 | 하지 않는 일 |
|---|---|---|
| `core` | 로그, 설정 파싱, 시간, 수학 타입, 입력 이벤트 정의, 고정 시간 간격 계산 | OS 호출(파일 읽기 제외), 그래픽 |
| `model` | VRM·glTF / PMX / FBX 파일 → 공통 규약의 렌더링용 데이터(정점·인덱스·머티리얼·텍스처·본), 바인드 포즈 굽기, 휴머노이드 본 이름 통일 (ADR-0009) | GPU 업로드, PNG/JPEG 디코딩 |
| `anim` | 휴머노이드 본 회전(상태별 코드 동작)·FK·스킨 행렬·표정 가중치 (ADR-0010) | 캐릭터 상태 결정, GPU 업로드 |
| `character` | 캐릭터 상태(대기/드래그/공중), 위치·속도, 중력, 애니메이션용 포즈 값 계산 | 창 이동, 그리기 |
| `ui` | 설정 창 (Dear ImGui): 앱 상태를 보여 주고 사용자가 한 일(`SettingsAction`)을 돌려줌, 테마·아이콘 (ADR-0016) | 앱 상태 변경, 설정 파일 쓰기, GPU 그리기(렌더러 백엔드가 함) |
| `platform` (API) | 창 생성, 이벤트 수집, 창 위치·클릭 영역·메뉴, 작업 영역 조회를 **인터페이스로** 정의 | 구현 |
| `platform/win32` | 위 인터페이스를 Win32로 구현 | 게임 로직 |
| `renderer` (API) | 렌더러 인터페이스와 렌더링 입력 데이터(`RenderScene`) 정의 | 구현 |
| `renderer/d3d11` | D3D11 + DXGI + DComp로 투명 스왑체인 생성, 렌더 패스 실행, 디바이스 손실 복구 | 캐릭터 로직 |
| `app` | 메인 루프, 이벤트 분배, 도메인 ↔ 창 ↔ 렌더러 사이 데이터 변환, 메뉴 처리 | OS·그래픽 API 직접 호출 |

## 5. 컴포넌트 구조

핵심 타입 관계입니다. 전체 멤버는 [상세 설계](../03-detailed-design/README.md)에 있습니다.

```mermaid
classDiagram
    direction LR
    class Application {
        -AppConfig config_
        -unique_ptr~IWindow~ window_
        -unique_ptr~IRenderer~ renderer_
        -CharacterController character_
        -ProceduralAnimator animator_
        -SettingsUi settingsUi_
        -FixedTimestep timestep_
        +run() int
        +loadModelAsync(path)
        +requestQuit()
    }
    class IWindow {
        <<interface>>
        +create(WindowDesc) bool
        +pollEvents(vector~Event~) void
        +setPosition(PointI) void
        +setSize(SizeI) void
        +workAreaAt(PointI) RectI
        +setClickThrough(bool) void
        +cursorPosition() PointI
        +showContextMenu(items, PointI) int
        +nativeHandle() void*
    }
    class IRenderer {
        <<interface>>
        +initialize(void*, SizeI, RendererOptions) bool
        +render(RenderScene) FrameResult
        +resize(SizeI) void
        +sampleAlpha(PointI) AlphaSample
        +shutdown() void
    }
    class CharacterController {
        +onPointerDown(Vec2)
        +onPointerMove(Vec2)
        +onPointerUp(Vec2)
        +onDoubleClick()
        +update(double dt)
        +pose() CharacterPose
    }
    class Win32Window
    class D3D11Renderer {
        -vector~unique_ptr~IRenderPass~~ scenePasses_
        -vector~unique_ptr~IRenderPass~~ overlayPasses_
        -SilhouettePass silhouette_
        -handleDeviceLost() bool
    }
    class IRenderPass {
        <<interface>>
        +create(D3D11Context) bool
        +execute(D3D11Context, RenderScene)
        +release()
    }
    class PlaceholderPass
    class MeshPass
    class ImGuiPass
    class SilhouettePass

    Application o-- IWindow
    Application o-- IRenderer
    Application *-- CharacterController
    IWindow <|.. Win32Window
    IRenderer <|.. D3D11Renderer
    D3D11Renderer *-- IRenderPass
    IRenderPass <|.. PlaceholderPass
    IRenderPass <|.. MeshPass
    IRenderPass <|.. ImGuiPass
    D3D11Renderer *-- SilhouettePass
```

## 6. 런타임 구조

### 6.1 스레딩 모델

**메인 스레드 하나 + 모델 로딩용 작업 스레드**입니다. 메인 스레드가 메시지 처리 → 업데이트 → 렌더링 → Present를 반복합니다.

- 메인 스레드 하나인 이유: Win32 창은 생성한 스레드에서만 메시지를 받고, D3D11 즉시 컨텍스트는 스레드 안전하지 않습니다. 작은 펫 하나에 멀티스레드는 복잡도 대비 이득이 없습니다.
- 작업 스레드(`std::async`)가 하는 일: 모델 파일 읽기, 텍스처 CPU 준비(디코딩·여백 채우기), 자세 경계 상자 계산. 클립을 바꿨을 때의 경계 상자 재계산과 텍스처 다시 준비도 같은 경로를 씁니다.
- 결과는 `std::future`(`pendingModel_`)로 받고, 메인 스레드가 매 프레임 준비됐는지만 확인해 다음 프레임에 교체합니다. GPU 리소스 생성은 메인 스레드에서 합니다. 작업은 한 번에 하나만 돌고, 소멸자가 끝나길 기다립니다.
- 스레드 사이에 공유하는 것: 로그 싱크(뮤텍스), 텍스처 여백 채우기 방식(`std::atomic`). 자세한 규칙: [app.md](../03-detailed-design/app.md)

### 6.2 시작 시퀀스

```mermaid
sequenceDiagram
    autonumber
    participant Main as main_win32
    participant Cfg as core::Config
    participant Win as Win32Window
    participant Rnd as D3D11Renderer
    participant App as Application

    Main->>Cfg: loadConfigFile("deskpet.ini")
    Cfg-->>Main: AppConfig (+경고 목록)
    Main->>Main: 로그 싱크·레벨 설정
    Main->>App: Application(config, window, renderer)
    Main->>App: 로더·설정 쓰기 함수 주입, loadModelAsync(모델 경로)
    Note over App: 모델은 작업 스레드에서 읽음 (§6.1)
    Main->>App: run()
    App->>Win: workAreaAt(저장된 위치)
    App->>Win: create(WindowDesc) — 작업 영역 전체를 덮는 오버레이 창
    Win-->>App: true
    App->>Rnd: initialize(hwnd, size, options)
    Note over Rnd: D3D11 디바이스 → 컴포지션 스왑체인<br/>→ DComp 타깃/비주얼 → 렌더 패스 생성
    Rnd-->>App: true
    App->>App: 저장된 위치 복원 또는 resetCharacterPosition()<br/>(오른쪽 아래, 바닥 위)
    App->>Win: show(), showTrayIcon()
    App->>App: 메인 루프 진입
```

### 6.3 프레임 루프

한 프레임의 처리 순서입니다. 업데이트는 **고정 시간 간격(60Hz)**, 렌더링은 **모니터 주사율(VSync)**에 맞춥니다 ([ADR-0004](adr/0004-fixed-timestep-update.md)).

```mermaid
sequenceDiagram
    autonumber
    participant App as Application
    participant Win as IWindow
    participant Chr as CharacterController
    participant Rnd as IRenderer

    loop 매 프레임 (종료 요청 전까지)
        App->>Win: pollEvents(events)
        Win-->>App: [PointerDown, PointerMove, ...]
        App->>Chr: onPointerXxx(...) 로 이벤트 전달 (설정 창 위의 입력은 설정 창으로)
        App->>App: applyLoadedModel() — 작업 스레드 결과가 있으면 교체
        App->>App: steps = timestep.advance(frameDelta)
        App->>App: refreshGround(), updateWalls() — 바닥(작업 표시줄·다른 창 위)과 좌우 벽
        loop steps 회 (보통 0~2회)
            App->>Chr: update(1/60초)
        end
        App->>Win: updateOverlay() — 발이 다른 모니터로 갔으면 오버레이 창을 옮김
        App->>App: updateAnimation() — 자세·표정·흔들림 → 스킨 행렬
        App->>App: scene = buildScene() (+ 설정 창이 열려 있으면 ImGui 그리기 데이터)
        App->>Rnd: render(scene)
        Note over Rnd: 장면이 같으면 Skipped (Present 생략)<br/>아니면 Clear(투명) → 렌더 패스들 → Present(VSync)
        Rnd-->>App: FrameResult
        App->>Win: setClickThrough(커서 아래 픽셀 알파 기준)
        Note over App: Skipped면 이벤트를 기다리며 쉼.<br/>숨김 중에는 갱신·렌더링 없이 이벤트만 기다림
    end
```

### 6.4 드래그 → 낙하 시나리오

`HTCAPTION`을 이용한 OS 기본 창 드래그는 드래그하는 동안 메인 루프를 멈추게 합니다(모달 루프). 그래서 드래그를 **직접 구현**합니다 ([ADR-0003](adr/0003-manual-window-drag.md)).

```mermaid
sequenceDiagram
    autonumber
    actor U as 사용자
    participant Win as Win32Window
    participant App as Application
    participant Chr as CharacterController

    U->>Win: 왼쪽 버튼 누름 (WM_LBUTTONDOWN)
    Win->>Win: SetCapture(hwnd)
    Win-->>App: PointerDown(화면 좌표)
    App->>Chr: onPointerDown(p)
    Note over Chr: 누른 위치와 잡은 오프셋 기록<br/>상태는 아직 Idle
    U->>Win: 마우스 이동 (WM_MOUSEMOVE)
    Win-->>App: PointerMove(p)
    App->>Chr: onPointerMove(p)
    Note over Chr: 4px 이상 움직임 → Dragged<br/>발 위치 = 커서 + 잡은 오프셋
    Note over App: 창은 그대로, 캐릭터가 오버레이 창 안에서 커서를 따라감
    U->>Win: 버튼 놓음 (WM_LBUTTONUP)
    Win->>Win: ReleaseCapture()
    Win-->>App: PointerUp(p)
    App->>Chr: onPointerUp(p)
    Note over Chr: 바닥보다 위 → Airborne
    loop 바닥에 닿을 때까지
        App->>Chr: update(dt) — 중력 가속
    end
    Note over Chr: 바닥 도달 → Idle + 착지 반동
```

### 6.5 캐릭터 상태 머신

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Dragged: 누른 채 임계 거리 이상 이동
    Dragged --> Airborne: 놓음 (발이 바닥보다 위)
    Dragged --> Idle: 놓음 (발이 바닥 위치 이하)
    Idle --> Airborne: 더블클릭 (점프) 또는 바닥이 아래로 이동
    Airborne --> Idle: 바닥에 닿음 (착지 반동 시작, 수평 속도는 미끄러짐)
    Airborne --> Dragged: 공중에서 붙잡음
    Idle --> Walk: 무작위 대기 시간 경과
    Walk --> Idle: 무작위 걷기 시간 경과
    Walk --> Dragged: 누른 채 임계 거리 이상 이동
    Walk --> Airborne: 점프 또는 바닥이 아래로 이동
```

놓는 순간 최근 드래그 속도로 던져지고(FR-16), 발 x는 가상 데스크톱 안에 머뭅니다(FR-17). 자세한 규칙: [character.md](../03-detailed-design/character.md) §4

### 6.6 GPU 디바이스 손실 복구

```mermaid
sequenceDiagram
    autonumber
    participant App as Application
    participant Rnd as D3D11Renderer
    participant DX as D3D11 / DXGI

    App->>Rnd: render(scene)
    Rnd->>DX: Present(1, 0)
    DX-->>Rnd: DXGI_ERROR_DEVICE_REMOVED
    Rnd->>DX: GetDeviceRemovedReason() — 원인 로그
    Rnd->>Rnd: releaseDeviceResources()<br/>(패스 → 렌더 타깃 → DComp → D2D → 스왑체인 → D3D 순)
    Rnd->>Rnd: createDeviceResources()
    alt 재생성 성공
        Rnd-->>App: FrameResult::DeviceRecovered
    else 재생성 실패
        Rnd-->>App: FrameResult::Fatal
        App->>App: 오류 로그 후 종료
    end
```

## 7. 렌더링 아키텍처

### 7.1 투명 창 합성 경로

레이어드 윈도우(`UpdateLayeredWindow`)는 매 프레임 GPU 결과를 CPU 메모리로 복사합니다. TinyDeskPet은 DirectComposition으로 **GPU 안에서** 합성합니다 ([ADR-0001](adr/0001-directcomposition-for-transparency.md)).

```mermaid
flowchart LR
    subgraph TinyDeskPet
        D3D["ID3D11Device<br/>(BGRA 지원)"]
        SC["컴포지션 스왑체인<br/>B8G8R8A8 · Premultiplied Alpha<br/>Flip Sequential · 버퍼 2개"]
        V["IDCompositionVisual"]
        T["IDCompositionTarget<br/>(HWND에 연결)"]
    end
    DWM["DWM"]
    Screen["화면"]
    D3D -- "렌더 타깃으로 그림" --> SC
    SC -- "SetContent" --> V
    V -- "SetRoot" --> T
    T -- "Commit" --> DWM
    DWM --> Screen
```

핵심 조건 세 가지:

1. 창은 `WS_EX_NOREDIRECTIONBITMAP` 스타일로 만들어 GDI용 비트맵을 만들지 않는다.
2. 스왑체인은 `CreateSwapChainForComposition`으로 만들고 `DXGI_ALPHA_MODE_PREMULTIPLIED`를 쓴다.
3. 모든 픽셀 출력은 **premultiplied alpha**여야 한다 (RGB에 이미 알파가 곱해진 값). 셰이더를 직접 작성할 때 반드시 지킨다.

### 7.2 렌더 패스 구조

렌더러는 패스를 **장면 패스**(3D)와 **오버레이 패스**(2D) 두 묶음으로 나눠, 등록된 순서대로 실행합니다.

```mermaid
flowchart LR
    Begin["프레임 시작<br/>RTV Clear(0,0,0,0)<br/>(지난 영역만)"] --> Mesh["MeshPass<br/>장면 영역 크기 텍스처<br/>(MSAA면 resolve)"]
    Mesh --> Copy["프레임으로 옮김<br/>복사 또는 SilhouettePass<br/>(바깥 테두리 외곽선)"]
    Copy --> Overlay["PlaceholderPass (Direct2D)<br/>→ ImGuiPass (설정 창)"]
    Overlay --> Present["Present(VSync)"]
```

- 3D는 화면 전체가 아니라 `RenderScene::sceneRegion` 크기의 텍스처에 그린 뒤 프레임의 그 자리로 옮깁니다. 화면 전체 MSAA는 지우기·resolve 비용이 화면 넓이에 비례하기 때문입니다 ([ADR-0011](adr/0011-fullscreen-overlay.md)).
- `MeshPass`는 MToon 툰 셰이딩과 반전 헐 외곽선을 그립니다 ([ADR-0012](adr/0012-mtoon-linear-color.md)). 외곽선 방식이 "외곽만"이면 옮기는 단계에서 `SilhouettePass`가 캐릭터 바깥 테두리에만 선을 그립니다 ([ADR-0017](adr/0017-silhouette-outline-and-auto.md)).
- 2D 오버레이는 3D를 옮긴 뒤에 프레임에 직접 그립니다. 모델이 없을 때의 플레이스홀더(Direct2D), 그 위에 설정 창(Dear ImGui, [ADR-0016](adr/0016-imgui-settings-window.md)) 순서입니다. 모두 같은 D3D11 디바이스와 백버퍼를 공유합니다.
- 장면(`RenderScene`)이 직전 프레임과 같으면 아무것도 그리지 않고 Present도 생략합니다.
- 패스는 디바이스 종속 리소스를 가지므로 디바이스 손실 시 `release()` → `create()`로 다시 만들어집니다.

## 8. 좌표계

```mermaid
flowchart TB
    subgraph Screen["화면 좌표계 (물리 픽셀, 원점 = 주 모니터 좌상단, y는 아래로 증가)"]
        subgraph Window["오버레이 창 = 발이 있는 모니터의 작업 영역"]
            subgraph Box["캐릭터 상자 (크기 W×H)"]
                Body(("캐릭터"))
                Feet["● 발 위치 = 상자 하단 중앙"]
            end
        end
        Ground["━━━━ 바닥 y = 작업 영역 하단 또는 다른 창의 윗변 ━━━━"]
    end
```

| 값 | 좌표계 | 소유자 |
|---|---|---|
| 캐릭터 발 위치 (`CharacterController::position`) | 화면 좌표, float | character |
| 오버레이 창 (`Application::overlay_`) | 화면 좌표, int | app (창 이동·크기는 platform) |
| 캐릭터 상자 (`Application::characterRect`) | 화면 좌표, int | app |
| 렌더링 좌표 (`RenderScene`) | 오버레이 창 내부 좌표 (0,0 = 창 좌상단) | renderer |

변환 규칙: `상자 좌상단 = (round(발.x − W/2), round(발.y − H))`, 창 내부 좌표는 여기서 오버레이 창 좌상단을 뺀 값입니다. 카메라는 상자를 화면 전체로 보고 맞추고, 투영한 클립 좌표를 상자가 오버레이 안에서 차지하는 자리로 옮깁니다(`boxToOverlay`). 뷰포트를 상자로 줄이지 않으므로 상자 밖으로 나간 머리카락·팔도 잘리지 않습니다. 이 변환은 `app`이 담당합니다 ([ADR-0011](adr/0011-fullscreen-overlay.md)).

- 프로세스는 **Per-Monitor DPI Aware V2**로 실행되어 모든 좌표가 물리 픽셀입니다. 상자 크기는 설정 크기 × DPI 배율 × 사용자 배율입니다.

## 9. 오류 처리와 로깅 정책

| 상황 | 처리 |
|---|---|
| 초기화 실패 (창, 디바이스 생성) | `bool` 반환 + `error` 로그 → `main`이 메시지 박스로 알리고 종료 코드 1 |
| HRESULT 실패 | `d3d11::check(hr, "설명")`으로 로그(호출 위치 포함) 후 `false` 반환 |
| 디바이스 손실 | 복구 시도 (§6.6) |
| 설정 값 오류 | 기본값 사용 + `warn` 로그 (프로그램 계속) |
| 프로그래밍 오류 (불변식 위반) | `assert` (Debug 빌드에서만) |
| 예외 | 표준 라이브러리 예외(`bad_alloc` 등)만 `main`에서 최종 포착. 우리 코드는 예외를 던지지 않음 |

로그는 `core::logging`을 통해 남기며, 출력 대상(싱크)은 `main`이 결정합니다. Windows에서는 `OutputDebugString`(Visual Studio 출력 창)과 `deskpet.log` 파일에 씁니다.

## 10. 빌드 구조

CMake 타깃 의존 그래프입니다. 점선 타깃은 Windows에서만 빌드됩니다.

서드파티 타깃(cgltf·ufbx·stb, Dear ImGui)은 우리 경고 옵션을 적용하지 않는 별도 타깃입니다.

```mermaid
flowchart BT
    core["deskpet_core<br/>(STATIC)"]
    model["deskpet_model<br/>(STATIC)"]
    anim["deskpet_anim<br/>(STATIC)"]
    ui["deskpet_ui<br/>(STATIC)"]
    thirdparty["deskpet_model_thirdparty<br/>(cgltf · ufbx · stb)"]
    imgui["deskpet_imgui<br/>(Dear ImGui)"]
    imguidx["deskpet_imgui_dx11<br/>(ImGui D3D11 백엔드)"]
    character["deskpet_character<br/>(STATIC)"]
    papi["deskpet_platform_api<br/>(INTERFACE)"]
    rapi["deskpet_renderer_api<br/>(INTERFACE)"]
    app["deskpet_app<br/>(STATIC)"]
    win32["deskpet_platform_win32<br/>(STATIC)"]
    d3d11["deskpet_renderer_d3d11<br/>(STATIC)"]
    exe["TinyDeskPet.exe<br/>(WIN32 실행 파일)"]
    tests["deskpet_tests<br/>(GoogleTest)"]

    model --> core
    model --> thirdparty
    anim --> model
    ui --> core
    ui --> imgui
    imguidx --> imgui
    character --> core
    papi --> core
    rapi --> core
    rapi --> model
    app --> character
    app --> model
    app --> anim
    app --> ui
    app --> papi
    app --> rapi
    win32 --> papi
    d3d11 --> rapi
    d3d11 --> imguidx
    exe --> app
    exe --> win32
    exe --> d3d11
    tests --> app

    style win32 stroke-dasharray: 5 5
    style imguidx stroke-dasharray: 5 5
    style d3d11 stroke-dasharray: 5 5
    style exe stroke-dasharray: 5 5
```

## 11. 배포 구조

릴리스 산출물은 설치가 필요 없는 zip입니다 (NFR-USE-01).

```
TinyDeskPet-<버전>-win64.zip
└── TinyDeskPet-<버전>-win64/
    ├── bin/
    │   ├── TinyDeskPet.exe    ← 버전 정보 리소스 포함, MSVC 런타임 정적 링크
    │   └── deskpet.ini        ← 기본 설정 (주석 포함)
    ├── README.md
    ├── CHANGELOG.md
    ├── LICENSE
    └── THIRD_PARTY_NOTICES.txt  ← ImGui·cgltf·ufbx·stb 저작권 고지
```

빌드부터 배포까지의 자동화는 [CI/CD 구현 문서](../05-devops/ci-cd-implementation.md)를 참고하세요.

## 12. 위험 요소와 기술 부채

| ID | 위험 / 부채 | 영향 | 대응 |
|---|---|---|---|
| RISK-01 | GPU 드라이버 리셋 시 DComp 창이 사라짐 | 펫이 조용히 사라짐 | 디바이스 손실 복구 구현 (FR-33) |
| RISK-02 | ~~`SetWindowRgn`의 도형 영역은 캐릭터 실루엣과 정확히 일치하지 않음~~ | 해결: 커서 아래 픽셀 알파로 `WS_EX_TRANSPARENT`를 켜고 끔 (FR-04) |
| RISK-03 | ~~단일 스레드에서 큰 VRM 로딩 시 프레임 멈춤~~ | 해결: 작업 스레드 로딩 (§6.1). 렌더 스레드가 멈추는 시간 0.7초 → 4ms | — |
| RISK-04 | Direct3D 디버그 레이어는 "그래픽 도구" 선택적 기능이 설치되어야 동작 | Debug 빌드 디바이스 생성 실패 | 디버그 플래그 실패 시 플래그 없이 재시도 |
| ~~DEBT-01~~ | ✅ 해소 (M1): 창 크기 × DPI 배율, `WM_DPICHANGED` 처리 | 사용성 | — |
| ~~DEBT-02~~ | ✅ 해소 (M1): 장면이 같으면 Present 생략 + 이벤트 대기 | 전력 소모 | — |

## 13. 아키텍처 의사결정 기록

| ADR | 제목 |
|---|---|
| [0001](adr/0001-directcomposition-for-transparency.md) | 투명 창 합성에 DirectComposition 사용 |
| [0002](adr/0002-platform-renderer-abstraction.md) | 플랫폼·렌더러 인터페이스 분리와 의존성 주입 |
| [0003](adr/0003-manual-window-drag.md) | OS 기본 창 드래그 대신 직접 드래그 구현 |
| [0004](adr/0004-fixed-timestep-update.md) | 고정 시간 간격 업데이트 |
| [0005](adr/0005-vrm-over-live2d.md) | 캐릭터 포맷으로 VRM 채택 |
| [0006](adr/0006-cmake-presets-ninja.md) | CMake Presets + Ninja Multi-Config 빌드 |
| [0007](adr/0007-github-actions-ci.md) | GitHub Actions 기반 CI/CD, Linux에서 이식 가능 모듈 검증 |
| [0008](adr/0008-vrm-before-interaction.md) | VRM 모델 표시를 M1 상호작용보다 먼저 진행 |
| [0009](adr/0009-multiple-model-formats.md) | VRM 외에 PMX·FBX 모델 형식 지원 |
| [0010](adr/0010-procedural-animation.md) | 코드로 계산하는 휴머노이드 애니메이션과 GPU 스키닝 |
| [0011](adr/0011-fullscreen-overlay.md) | 화면 전체 오버레이 창 + 픽셀 단위 클릭 통과 |
| [0012](adr/0012-mtoon-linear-color.md) | MToon 셰이딩과 선형 색공간 (셰이더에서 sRGB 변환) |
| [0013](adr/0013-motion-clip-retargeting.md) | 모션 파일 재생 — 월드 델타로 통일한 리타기팅 (대체됨: ADR-0014) |
| [0014](adr/0014-motion-clip-extensions.md) | 모션 클립 확장 — 손가락·비휴머노이드 본·엉덩이 이동·반복 구간 |
| [0015](adr/0015-plain-gltf-humanoid-and-clip-selection.md) | 일반 glTF의 본 이름 매핑, 소품 메시 버리기, 파일 안 애니메이션 고르기 |
| [0016](adr/0016-imgui-settings-window.md) | Dear ImGui 설정 창 |
| [0017](adr/0017-silhouette-outline-and-auto.md) | 외곽선 자동 선택과 화면 실루엣 외곽선 |
