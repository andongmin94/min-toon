# 민툰 · MinToon

**Unreal Engine 5.9용 C++ 툰 셰이딩 에디터 플러그인** · 1.3.1 · Win64

레벨에서 캐릭터와 배경을 선택하면 민툰이 슬롯별로 툰 머티리얼과 외곽선을 적용합니다.
원본의 색상 맵과 노멀맵을 가져와 무광으로 칠하고 눈동자와 입선을 살립니다. 광택은 원본에 있거나 직접 올릴 때만 나타납니다.
얼굴 그림자는 태양 방향과 머리 회전을 따라 바뀝니다.
생성한 에셋은 언리얼의 **Substrate Toon BSDF**와 **Toon Profile**을 사용하므로
시퀀서, Movie Render Queue(MRQ), 패키지 게임에서 별도 민툰 런타임 없이 렌더링할 수 있습니다.

[설치](#설치) · [첫 장면](#첫-장면) · [스타일 조정](#스타일-조정) · [VRM과 자동화](#vrm과-자동화) · [검증 결과](#검증-결과) · [개발과 검증](#개발과-검증)

## 설치

런처판 **UE 5.9.0 / Windows 64비트**에서 검증했습니다. 기본 메뉴는 Python과 VRM4U 없이 동작합니다.

### 설치용 ZIP을 가진 경우

에디터를 닫고 `MinToon-1.3.1-UE5.9-Win64.zip`을 프로젝트의 `Plugins` 폴더에 풉니다.
프로젝트 폴더를 기준으로 `Plugins/MinToon/MinToon.uplugin`이 있는지 확인합니다.

### GitHub에서 소스를 받은 경우

UE 5.9용 C++ 빌드 도구가 필요합니다. 저장소 루트에서 PowerShell을 열고 `-Engine`에 실제 엔진 설치 경로를 지정합니다.

```powershell
.\Build\Package.ps1 -Engine 'C:\Program Files\Epic Games\UE_5.9'
```

`Dist`에 생성된 ZIP을 위와 같이 설치합니다. 프로젝트에서 직접 빌드할 경우 `MinToon.uplugin`, `Source`, `Content`를
`Plugins/MinToon`에 복사한 뒤 프로젝트의 에디터 타깃을 빌드합니다.

### 프로젝트 설정

1. 에디터에서 **편집 → 플러그인**을 열고 **MinToon**을 활성화합니다.
2. **프로젝트 세팅 → 렌더링**에서 **Substrate**를 켜고 **Blendable GBuffer**를 선택합니다.
3. 에디터를 재시작하고 **툴(Tools) → MinToon** 메뉴가 보이는지 확인합니다.

## 첫 장면

조명이 있는 레벨에 큐브를 하나 놓고 선택한 뒤 **툴 → MinToon → Stylize selected actors**를 실행합니다.
뷰포트에서 명암과 외곽선을 확인하고 레벨을 저장합니다. 여러 액터를 함께 선택해도 됩니다.

| 메뉴 | 용도 |
| --- | --- |
| **Stylize selected actors** | 선택한 액터의 메시 슬롯에 툰 재질과 외곽선을 적용합니다. 원본 메시 에셋은 유지합니다. |
| **Apply lighting preset** | 방향광, 하늘 대기, 스카이 라이트, 높이 안개, 포스트 프로세스 볼륨을 설정합니다. 각 종류별로 처음 찾은 액터를 수정하고, 없으면 추가합니다. |
| **Create starter materials** | 직접 편집할 기본 프로필, 부모 머티리얼, 인스턴스를 하나씩 만듭니다. 스타일 적용 전에 실행할 필요는 없습니다. |

**Ctrl+Z**로 스타일 적용을 취소하면 액터의 원래 재질과 외곽선이 복원됩니다.
저장된 인스턴스는 다시 적용해도 편집한 값을 유지합니다. 같은 액터 안에서 슬롯 하나라도 기존 에셋과 충돌하면
재질을 교체하기 전에 중단합니다. 이때 이미 생성한 에셋과 먼저 처리한 다른 액터의 변경은 남습니다.

## 스타일 조정

콘텐츠 브라우저의 **Content → MinToon → V14**에서 `Instances/<액터>/MI_*` 인스턴스를 엽니다.
`Style/TP_MinToon_*`은 같은 파트가 공유하는 확산·반사 램프와 그림자 감쇠를 바꿉니다.

| 조정할 부분 | 인스턴스 그룹 | 주요 설정 |
| --- | --- | --- |
| 피부와 옷 | Surface | `BaseColorTexture`와 `BaseColor`는 원본, `StyleTint`는 추가 색상입니다. `Roughness`, `Specular`, `Anisotropy`로 광택을 조절합니다. 기본은 `Specular` 0인 무광입니다. |
| 표면 굴곡과 발광 | Surface | `NormalTexture`, `NormalStrength`, `EmissiveColor` |
| 반사와 림라이트 | Reflections | `MatCapTexture`, `MatCapStrength`, `RimColor`, `RimPower`, `RimStrength`. 원본에 있을 때만 켜집니다. |
| 머리카락 | Hair | `HairBandStrength`, `HairBandWidth`, `HairBandOffset`, `HairBandColor`로 띠를 조절합니다. 기본은 띠와 반사가 없는 무광입니다. `HairBandStrength`를 0.3 정도로 올리면 띠가 나타납니다. 별도 광택 재질은 `GlintStrength`를 씁니다. |
| 눈동자 | Eyes | `IrisDefinition`, `IrisFill`, `CatchlightCenter`, `CatchlightRadius`, `CatchlightStrength`, `CatchlightColor` |
| 입선 | Lips | `LipLineStrength`, `LipLineColor` |
| 얼굴 명암 | Face Shadow | `FaceTrackHead`, `FaceYaw`, `FaceShadowStrength`, `FaceShadowSoftness`, `FaceShadowColor`, `FaceShadowEyeNear`, `FaceShadowEyeFar` |
| 안경과 반투명 | Transparency | `LensClarity`, `Opacity`, `ContactFade`. 렌즈는 유리막이 옅게 보이는 0.35에서 시작합니다. |
| 외곽선 | Outline · `MI_*_Outline` | `OutlineWidth`, `OutlineWidthTexture`, `OutlineColor`, `OutlineTintFromTexture`, `OutlineDepthBias` |

**자동 분류**는 스켈레탈 메시의 한국어·영어·일본어·중국어 슬롯명을 단서로 사용합니다.
`MaterialSlot_0`처럼 이름만으로 구분할 수 없는 슬롯은 원본 재질명도 확인합니다.
기본은 모두 무광이며, 금속·보석·단추 같은 장식 슬롯에만 반사를 더합니다.
머리 광택 슬롯에 실제 색상 맵이 지정돼 있으면 RGB와 알파를 곱해 머리카락에 더합니다.
임의의 약어, 여러 파트가 섞인 슬롯, 특수 합성 재질은 적용 결과를 확인하세요.

<details>
<summary>얼굴 그림자와 눈·입 세부 설정</summary>

방향광의 **Atmosphere Sun Light**를 켜고 인덱스를 `0`으로 설정합니다. 기본 정면은 메시 로컬 +Y, 위쪽은 +Z입니다.
`FaceTrackHead`는 스키닝 전후의 삼각형 방향으로 머리 회전을 추정합니다. `FaceYaw`는 +Y가 0도, +X가 90도인 보정값입니다.
시퀀서에서 회전을 직접 지정할 때는 `FaceTrackHead`를 `0`으로 둡니다. `FaceShadowStrength`를 `0`으로 두면 마스크 효과를 끕니다.

- **원본 마스크**는 VRM4U의 UV 애니메이션 또는 림 입력에서 이름에 `Face_SDF`나 `SDF_Face`가 들어간 sRGB 이미지를 찾습니다. `SourceFaceSDF`에 연결하고 `UseSourceFaceSDF`를 `1`로 설정합니다.
- **자동 마스크**는 LOD 0의 UV0에 1024×1024 선형 텍스처를 만듭니다. `FaceSDF/T_FaceSDF_*`의 R·G는 양쪽 그림자 임계값, B는 눈동자 영역, A는 입선의 반전 마스크입니다. 원본 sRGB 마스크가 있으면 그림자는 원본에서, 눈과 입은 자동 마스크에서 읽습니다.
- **눈동자**가 별도 슬롯이면 `Iris/T_Iris_*`에 각 눈의 좌표를 저장합니다. 얼굴과 한 슬롯이면 좌우 눈 본을 식별할 수 있을 때만 해당 영역을 분리합니다. 눈동자 내부의 R·G는 눈 좌표입니다. 입선은 입 주변의 좁고 수평에 가까운 열린 경계에서 찾습니다.
- **눈의 그림자**는 눈 위 피부의 임계값을 원본 또는 자동 마스크에서 읽어 한쪽 눈씩 함께 어두워지게 합니다. 눈동자와 불투명한 흰자에 적용됩니다. 해가 있는 쪽 눈은 `FaceShadowEyeNear`, 반대쪽은 `FaceShadowEyeFar`이며 값이 작을수록 먼저 어두워집니다. `IrisFill`(기본 0.65)은 눈동자가 조명과 무관하게 유지하는 밝기입니다.
- **직접 그린 마스크**를 쓰려면 `UseSourceFaceSDF`를 `0`으로 두고 `FaceSDF`에 선형 마스크를 지정합니다. 그림자만 그렸다면 `IrisDefinition`과 `LipLineStrength`도 `0`으로 설정합니다.

좌우 UV가 겹치거나 얼굴과 몸이 같은 슬롯에 있으면 자동 마스크가 어긋날 수 있습니다.
표정으로 얼굴이 크게 변형될 때는 머리 회전 추정치를 확인하세요. 앞머리 전용 투영 그림자는 지원하지 않습니다.

</details>

<details>
<summary>외곽선이 끊기거나 반투명 면이 겹칠 때</summary>

- **외곽선**은 슬롯별 오버레이로 뒷면을 확장합니다. 몸·옷은 1.65 px, 얼굴은 1.88 px, 머리카락은 1.75 px, 스태틱 메시 배경은 1.85 px로 시작합니다. 반투명과 별도로 분리한 눈·눈썹·입·광택에는 선을 덧그리지 않습니다.
- **두께와 색**은 카메라 깊이와 원본 텍스처를 반영합니다. 마스크드 재질에서만 알파로 선을 자릅니다. `OutlineWidth`는 투시 카메라의 화면 픽셀 기준이며 `OutlineMaxWidth`는 실제 확장 거리의 상한입니다. 기본 상한은 2 cm이고, 안경테는 멀리서 선이 테보다 굵어지지 않도록 0.06 cm로 시작합니다.
- **모서리**가 갈라지는 볼록한 소품은 `OutlineFromPivot`을 1에 가깝게, 오목한 물체는 0에 가깝게 조정합니다. 배경은 물체의 축별 크기를 반영해 넓고 얇은 바닥에도 선을 유지합니다. 열린 메시나 먼 피사체에서는 선이 끊기거나 얇아질 수 있습니다.
- **반투명**은 텍스처 알파와 `Opacity`를 곱합니다. 피부와 겹친 면의 얼룩은 `ContactFade`로 줄입니다. 기본값은 0.01 cm입니다. 렌즈의 `LensClarity`를 높이면 반사와 불투명도가 줄어듭니다. 겹친 면의 정렬, 굴절, 색 투과, 특수 합성은 원본과 다를 수 있습니다.
- **그림자**가 검게 보이면 스카이 라이트의 실시간 캡처와 간접광을 확인합니다. 조명 프리셋은 태양 광원 각도 0.35도와 스카이 라이트 강도 1.35를 사용합니다. 방향광의 색상과 후처리 채도·대비도 조절하므로 기존 레벨에서 실행할 때는 결과를 확인하세요.

</details>

## VRM과 자동화

VRM 파일을 가져올 때는 [VRM4U](https://github.com/ruyo/VRM4U)를 별도로 설치합니다.
가져온 캐릭터를 레벨에 놓고 **Stylize selected actors**를 실행합니다.
민툰은 UE 슬롯의 블렌드 모드, 색상, 텍스처, 양면 설정과 마스크 임계값을 읽습니다.
PMX 정지 화면 검증에는 VRM4U의 추가 확장자 목록에 `pmx`를 지정했습니다. 파일 가져오기는 해당 임포터에서 처리합니다.

| VRM4U에서 가져오는 값 | 적용 방식 |
| --- | --- |
| 기본 색상 | 슬롯에 지정된 `MainTex` 또는 `gltf_tex_diffuse`를 우선합니다. 색상 조정은 `StyleTint`로 분리합니다. |
| 노멀맵과 강도 | `BumpMap` 또는 `Normal`의 노멀맵을 연결합니다. 원본 강도가 `0`이면 텍스처를 보존하고 효과는 끕니다. |
| 반사와 림라이트 | `SphereAdd` 또는 `MatCap`에 지정된 sRGB 이미지를 시점에 따라 투영합니다. 림 색상과 프레넬 지수를 읽고, 검은 림은 끕니다. |
| 외곽선 마스크 | sRGB로 가져온 `OutlineWidthTexture` 또는 `OutlineWidthMultiply`의 빨간색 채널로 위치별 선 두께를 조절합니다. |
| 얼굴 그림자 | 원본 얼굴 마스크와 민툰이 생성한 마스크 중 하나를 사용합니다. 위의 얼굴 그림자 설정에서 바꿀 수 있습니다. |

반사가 강하면 `MatCapStrength`를 낮추세요. 이 값은 자동으로 연결된 반사 맵에서 `1`이며, `0`이면 꺼집니다.
MToon 전용 셰이드·림 텍스처의 합성과 모든 조명 계산을 재현하지는 않습니다. 피부색과 안경의 반사색은 원본과 다를 수 있습니다.

<details>
<summary>기존 프로젝트 이전과 Python으로 에셋 경로 지정하기</summary>

UE 5.8 프로젝트는 사본을 UE 5.9에서 엽니다. 플러그인을 교체할 때 이전 `init_unreal.py`와 빌드 파일이
새 설치 폴더에 남지 않도록 합니다. 프로젝트의 `Content`에 저장한 에셋은 보존합니다.

**1.0~1.3.0에서 이전할 때** 원본 재질이 연결된 액터를 선택해 스타일을 다시 적용합니다.
1.3.1의 기본 경로는 `/Game/MinToon/V14`이며 처음 실행할 때 `Style`에 공용 에셋 18개를 생성합니다.
이전 라이브러리와 인스턴스는 그대로 남고, 직접 조정한 값은 옮겨지지 않습니다. 기본 재질 생성 메뉴는 `/Game/MinToon`을 사용합니다.

원본 UV나 재질을 바꿔 새 마스크가 필요하면 에디터 블루프린트의 **Stylize Actor** 노드에서
**Root**에 새 폴더를 지정합니다. 경로는 `/Game/` 아래에 영문, 숫자, 밑줄을 사용합니다.
재질을 따로 편집할 액터는 폴더명이 겹치지 않도록 이름을 구분합니다.

Python Editor Script Plugin을 켰다면 콘솔에서도 같은 C++ 기능을 호출할 수 있습니다.

```python
import unreal
from mintoon import apply_lighting_preset, stylize_actor

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for actor in actors.get_selected_level_actors():
    stylize_actor(actor, "/Game/MinToon/V14")
```

`part="Hair"`로 파트를 직접 지정하거나 `outline=False`로 외곽선을 생략할 수 있습니다.
레벨 조명까지 바꾸려면 `apply_lighting_preset()`을 실행합니다.

</details>

## 검증 결과

Windows 11 · UE 5.9.0(CL 61469031)에서 확인했습니다.
**1.3.0**과 **1.3.1** 표시는 2026년 12월 22일에 해당 버전으로, 나머지는 12월 13일에 1.2로 확인한 결과입니다.
장면 검증은 DX12 · SM6로 진행했습니다.
다른 플랫폼과 엔진 버전은 아직 검증하지 않았습니다.

| 항목 | 결과 |
| --- | --- |
| **1.3.1** · 설치용 ZIP | ZIP을 빈 프로젝트에 풀어 민툰을 로드하고, 기본 경로 `V14`에 무광 재질과 외곽선이 생성됨을 확인했습니다. |
| 설치용 ZIP | 엔진 기본 플러그인을 끈 빈 프로젝트에서 민툰만 로드했습니다. Python과 VRM4U가 없어도 C++ 라이브러리가 등록됐습니다. 별도로 Python 자동화를 켜고 두 액터를 저장한 뒤 새 에디터에서 재적용해 인스턴스와 외곽선이 유지됨을 확인했습니다. |
| **1.3.1** · UE 에디터 | C++ 모듈을 빌드하고 재질 컴파일, 실행 취소, 재적용, 충돌 처리, 무광 기본값 등 스모크 테스트 17개를 통과했습니다. |
| 슬롯 분류 | 임시 스켈레탈 메시에서 다국어·숫자·일반 슬롯명 18가지에 두 번씩 적용했습니다. 두 번째 적용에서 추가 인스턴스가 생기지 않았습니다. |
| VRM과 배경 | VRM 2개의 17개 슬롯과 배경 소품 8개를 검사했습니다. 원본과 민툰 1.0·1.1·1.2를 동일한 여섯 구도에서 비교했습니다. |
| **1.3.1** · 눈 그림자 | VRM 2개를 태양 방향 네 가지로 렌더링해, 그늘진 쪽 눈이 주변 피부와 함께 어두워지고 밝은 쪽 눈은 유지됨을 확인했습니다. 눈이 별도 슬롯인 모델과 얼굴에 합쳐진 모델을 하나씩 썼습니다. |
| **1.3.0** · 무광 기본값 | VRM 2개와 UE 기본 마네킹에 적용해 머리와 옷의 덧붙은 광택이 사라졌음을 확인했습니다. 첫 번째 VRM은 12초 시퀀스를 1920×1080, 24 fps, 288프레임으로 렌더링했습니다. |
| 외부 모델 정지 화면 | VRM4U로 가져온 PMX 1개의 슬롯 32개를 이름 변경 없이 처리하고 모든 기본 색상 텍스처가 일치함을 확인했습니다. 모델은 제공하지 않습니다. |
| 얼굴과 반투명 | 원본 얼굴 마스크 2개와 자동 마스크를 확인했습니다. 머리뼈 방향으로 계산한 수동 보정과 자동 추적을 비교하고 반투명 홍채, 렌즈, 입선, 머리 광택을 확인했습니다. |
| 시퀀서와 MRQ | 카메라 이동, 태양 회전, 표정과 동작을 담은 8초 시퀀스를 1280×720, 24 fps로 렌더링했습니다. 총 192프레임을 출력했습니다. 이때는 동작 변환에서 다리가 움직이지 않았고, 이후 `create_motion_scene.py`를 고쳤습니다. |
| Win64 Development | 맵 8개를 포함해 총 947개 패키지를 쿠킹했습니다. 쿠킹 오류와 경고는 각각 0건이었습니다. 패키지 실행 파일에서 1.2 정지·동작 맵을 열고 시퀀스 재생과 두 장면의 캡처를 확인했습니다. |
| **1.3.1** · Python | 모의 API를 포함한 소스 단위 테스트 18개가 통과했습니다. |

**이전 검증**에서 1.0의 독립 설치와 메뉴 3종, 실내 Lumen 간접광을 확인했습니다.
검증용 VRM4U 패치를 적용한 환경에서 `AI.Toolsets.VRM4U` 테스트 11개가 통과했습니다.

**로그 참고**

에디터 시작 시 `LogAutomationTest`의 `Condition failed`가 14건 기록됐습니다.
민툰과 VRM4U가 없는 빈 프로젝트에서도 같은 현상이 발생했습니다.
엔진 기본 플러그인을 모두 끈 최소 구성에서만 Cascade가 등록하는 `fx.GPUSimulationTextureSizeX/Y`를 찾을 수 없다는 로그 2건이 추가됐습니다.
빌드 시 Fab의 `ToolsetRegistry` 의존성 경고와 게임 시작 시 `PerfToolset.CsvProfilerToolset` 등록 경고도 있습니다.

## 개발과 검증

[소스 저장소](https://github.com/andongmin94/min-toon)의 `Tests/Project/MinToonValidation.uproject`에서 검증합니다.
아래 명령은 저장소 루트에서 PowerShell로 실행합니다. 검증 프로젝트와 VRM4U 패치, 모델은 설치용 ZIP에 포함되지 않습니다.

<details>
<summary>Python 소스 검사</summary>

```powershell
python -m compileall -q -x '[\\/]Project[\\/]' Content/Python Tests
python -m unittest discover -s Tests -p 'test_*.py' -v
```

GitHub Actions도 이 범위만 검사합니다. 셰이더 컴파일과 렌더링은 아래 UE 검증으로 확인합니다.

</details>

<details>
<summary>선택 사항 · VRM4U 검증 환경 준비</summary>

[VRM4U 2026-12-11 릴리스](https://github.com/ruyo/VRM4U/releases/tag/v1.2026.12.11)에서
`VRM4U_5_9_20261211.zip`을 받아 `Tests/Project/Plugins/VRM4U`에 설치합니다.
이 버전의 새 설치본에만 아래 패치를 한 번 적용한 뒤, 다음 절차에 따라 에디터를 빌드합니다.

```powershell
git apply --check --ignore-space-change Tests/VRM4U-5.9.patch
if ($LASTEXITCODE -eq 0) { git apply --ignore-space-change Tests/VRM4U-5.9.patch }
```

패치는 UE 5.9 API, 테스트 등록, 모프 커브와 고정 부품의 스킨 가중치, 패키지 참조를 수정합니다.
같은 모델을 다시 가져와 비교했을 때 커브 274개, 키 27,686개의 시간과 값, 모프 타깃 이름 168개가 일치했습니다.

빌드 후 `/VRM4U/Util/BaseCharacter/Mesh/SKEL_VRoidSimple`을 UE 5.9에서 한 번 다시 저장해
이전 엔진의 `/Engine/EngineMeshes/Humanoid` 참조를 정리합니다.
패치 전에 가져온 모델에서 빈 `VRM_Character` 패키지 오류가 나면 해당 `VA_*_VrmAssetList`도 다시 저장합니다.

</details>

<details>
<summary>에디터 빌드와 스모크 테스트</summary>

에디터를 닫고 `$Engine`을 실제 설치 경로로 지정합니다. 이후 장면 생성과 렌더링에도 같은 PowerShell 세션을 사용합니다.
검증용 프로젝트에는 Python Editor Script Plugin, Editor Scripting Utilities와 Movie Render Queue가 활성화돼 있습니다.

```powershell
$Repo = (Get-Location).Path
$Engine = 'C:\Program Files\Epic Games\UE_5.9'
$Project = "$Repo\Tests\Project\MinToonValidation.uproject"
$Install = "$Repo\Tests\Project\Plugins\MinToon"
$Cmd = "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Editor = "$Engine\Engine\Binaries\Win64\UnrealEditor.exe"

New-Item -ItemType Directory -Path "$Install\Content\Python\mintoon" -Force | Out-Null
Copy-Item -LiteralPath "$Repo\MinToon.uplugin","$Repo\Source" -Destination $Install -Recurse -Force
Copy-Item "$Repo\Content\Python\mintoon\*.py" -Destination "$Install\Content\Python\mintoon" -Force
& "$Engine\Engine\Build\BatchFiles\Build.bat" UnrealEditor Win64 Development "-Project=$Project" -WaitMutex -NoHotReloadFromIDE
if ($LASTEXITCODE -ne 0) { throw "MinToon editor build failed" }

& $Cmd $Project "-ExecutePythonScript=$Repo\Tests\unreal_smoke.py" -unattended -nosplash -log
```

종료 코드 `0`과 로그의 `Ran 17 tests`, `OK`, `MinToon native asset checks passed`를 확인합니다.
검사는 임시 경로 `/Game/MinToonSmoke`를 사용합니다. 이 폴더가 이미 있으면 기존 파일을 보존하고 중단합니다.

</details>

<details>
<summary>기본 장면, 실내 Lumen, VRM 장면과 뷰포트 캡처</summary>

장면 생성 전에 작업을 저장합니다. 기존 출력 폴더가 있으면 생성을 중단하므로, 다시 만들 때는
해당 검증용 폴더만 `Tests/Project/Content` 밖으로 옮겨 둡니다.

```powershell
& $Cmd $Project "-ExecutePythonScript=$Repo\Tests\create_validation_scene.py" -unattended -nosplash -log
& $Cmd $Project "-ExecutePythonScript=$Repo\Tests\create_lumen_scene.py" -unattended -nosplash -log

# VRM 장면은 VRM4U를 설치한 경우에만 실행합니다.
$env:MINTOON_VRM = 'C:\Models\character.vrm'
# $env:MINTOON_SECOND_VRM = 'C:\Models\second.vrm'
& $Cmd $Project "-ExecutePythonScript=$Repo\Tests\create_vrm_scene.py" -unattended -nosplash -log
```

캡처는 GUI 에디터에서 실행합니다. 백그라운드에서도 스카이 라이트가 갱신되도록 프레임 제한을 해제합니다.

```powershell
$env:MINTOON_MAP = '/Game/MinToonValidation/L_MinToonValidation'
& $Editor $Project "-ExecCmds=py $($Repo.Replace('\','/'))/Tests/capture_views.py" `
  '-ini:EditorSettings:[/Script/UnrealEd.EditorPerformanceSettings]:bThrottleCPUWhenNotForeground=False'
```

촬영 대상은 준비 단계부터 표시합니다. 숨겼던 액터를 다시 표시한 직후 찍은 첫 화면에서 반투명 홍채가 누락된 사례가 있었습니다.
PNG는 `Tests/Project/Saved/MinToonCaptures`에 저장됩니다. VRM 장면은 `$env:MINTOON_MAP`을
`/Game/MinToonVRM/L_MinToonVRM`으로 바꿉니다. 실내 비교는 `/Game/MinToonLumen/L_MinToonLumen`으로 바꾸고
`$env:MINTOON_LUMEN`을 `0`과 `1`로 설정해 각각 캡처합니다. 비교 후에는 `Remove-Item Env:MINTOON_LUMEN`으로 설정을 지웁니다.

</details>

<details>
<summary>시퀀서 렌더링과 Win64 패키징</summary>

VRM 장면을 만든 다음 엔진의 `Templates/TemplateResources/High/Characters/Content/Mannequins`를
`Tests/Project/Content/Characters/Mannequins`로 복사합니다.
`create_motion_scene.py`가 마네킹 동작 3개를 첫 번째 모델에 맞게 변환하고 표정, 카메라, 방향광 키를 추가합니다.

```powershell
& $Cmd $Project "-ExecutePythonScript=$Repo\Tests\create_motion_scene.py" -unattended -nosplash -log
& $Editor $Project /Game/MinToonMotion/L_MinToonMotion -game `
  -LevelSequence=/Game/MinToonMotion/LS_MinToonMotion -MoviePipelineConfig=/Game/MinToonMotion/MRQ_MinToonMotion `
  -RenderOffscreen -unattended -nosplash -NoLoadingScreen
```

프레임은 `Tests/Project/Saved/MinToonMotion`에 저장됩니다. 걷다가 멈춰 카메라를 보는 12초 장면은
`create_short_scene.py`로 만들고, 위 명령의 `MinToonMotion`을 모두 `MinToonShort`로 바꿔 렌더링합니다.

아래 예시는 새 프로젝트에서 생성한 네 맵을 패키징합니다.
버전별 비교 맵은 로컬 검증에만 사용했습니다. 에디터가 생성한
`Tests/Project/Config/DefaultInput.ini`를 유지합니다.

```powershell
$Maps = @(
    '/Game/MinToonValidation/L_MinToonValidation'
    '/Game/MinToonVRM/L_MinToonVRM'
    '/Game/MinToonMotion/L_MinToonMotion'
    '/Game/MinToonLumen/L_MinToonLumen'
)
& "$Engine\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Project" -noP4 `
  -platform=Win64 -clientconfig=Development -build -cook -stage -pak -package -archive `
  "-archivedirectory=$Repo\Tests\Project\Saved\UE59\Packaged" "-map=$($Maps -join '+')"
```

`Tests/Project/Saved/UE59/Packaged/Windows/MinToonValidation.exe`에 맵 경로와
`-ExecCmds="r.HighResScreenshotDelay 72,HighResShot 1280x720"`을 전달하면 `MinToonValidation/Saved/Screenshots`에 실행 화면이 저장됩니다.
첫 실행 직후의 캡처에 배경만 보이는 경우가 있어 검증 시에는 렌더링을 72프레임 진행한 뒤 촬영했습니다.

</details>

## 다음 단계

실제 제작 장면에서 겹친 UV와 가는 머리카락 끝을 확인하고, 필요한 부분은 캐릭터별 마스크와 외곽선 두께를 조정합니다.

## 라이선스

민툰의 배포 라이선스는 아직 정해지지 않았습니다. VRM4U와 사용자가 가져온 모델에는 각 원본의 이용 조건이 적용됩니다.
