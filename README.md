# 민툰 · MinToon

**Unreal Engine 5.9용 C++ 툰 셰이딩 에디터 플러그인** · 1.0.0 · Win64

레벨에서 캐릭터와 배경을 선택하면 민툰이 슬롯별로 툰 머티리얼과 외곽선을 적용합니다.
원본 색상과 텍스처를 가져오고, 얼굴에는 태양 방향에 따라 그늘이 바뀌는 마스크를 만듭니다.
생성한 에셋은 언리얼의 **Substrate Toon BSDF**와 **Toon Profile**을 사용하므로
시퀀서, Movie Render Queue(MRQ), 패키지 게임에서 별도 민툰 런타임 없이 렌더링할 수 있습니다.

[설치](#설치) · [첫 장면](#첫-장면) · [스타일 조정](#스타일-조정) · [VRM과 자동화](#vrm과-자동화) · [검증 결과](#검증-결과) · [개발과 검증](#개발과-검증)

## 설치

런처판 **UE 5.9.0 / Windows 64비트**에서 검증했습니다. 기본 메뉴는 Python과 VRM4U 없이 동작합니다.

### 설치용 ZIP을 가진 경우

에디터를 닫고 `MinToon-1.0.0-UE5.9-Win64.zip`을 프로젝트의 `Plugins` 폴더에 풉니다.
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
민툰이 저장한 에셋은 남아 있으므로 다시 적용해도 편집한 값을 유지할 수 있습니다.

## 스타일 조정

콘텐츠 브라우저의 **Content → MinToon**에서 수정할 대상을 찾습니다.

| 바꾸려는 항목 | 에셋 경로 | 주요 설정 |
| --- | --- | --- |
| 파트별 명암과 하이라이트 | `Style/TP_MinToon_*` | 확산·반사 램프, 간접광, 그림자 감쇠 |
| 특정 액터의 색과 광택 | `Instances/<액터>/MI_*` | `BaseColorTexture`, `BaseColor`, `Roughness`, `Specular`, `Anisotropy` |
| 림라이트와 발광 | 같은 슬롯의 인스턴스 | `RimColor`, `RimPower`, `RimStrength`, `EmissiveColor` |
| 외곽선 색과 두께 | `Instances/<액터>/MI_*_Outline` | `OutlineColor`, `OutlineWidth`, `OutlineDepthBias` |
| 얼굴 그림자 | 얼굴 슬롯 인스턴스와 `FaceSDF/T_FaceSDF_*` | `FaceSDF`, `FaceYaw`, `FaceShadowStrength`, `FaceShadowSoftness`, `FaceShadowColor` |

스켈레탈 메시는 슬롯 이름에 따라 몸·옷(1.45 px), 얼굴(1.6 px), 머리카락(1.4 px)용 외곽선을 씁니다.
스태틱 메시에는 배경 스타일(1.85 px)을 적용합니다. 반투명 슬롯에는 외곽선을 그리지 않습니다.

<details>
<summary>얼굴에 그늘이 지는 방향과 모양 바꾸기</summary>

민툰은 `Face`, `FaceSkin` 같은 피부 슬롯에서 LOD 0의 UV0과 얼굴 중심면까지의 부호 있는 거리를 이용해
512×512 선형 마스크를 만듭니다. R과 G 채널에 좌우 광원의 그림자 임계값을 저장합니다.
눈, 눈썹, 입 같은 세부 슬롯에는 자동 마스크를 적용하지 않습니다.

- 방향광에서 **Atmosphere Sun Light**를 켜고 인덱스를 `0`으로 설정합니다.
- `FaceYaw`는 로컬 +Y가 0도, +X가 90도입니다. 머리뼈만 회전하는 동작에는 시퀀서에서 별도로 키를 넣습니다.
- `FaceShadowStrength`를 `0`으로 두면 얼굴 마스크 효과가 꺼집니다. 경계 폭은 `FaceShadowSoftness`로 조절합니다.
- 좌우 UV가 겹치거나 얼굴과 몸이 한 슬롯에 있으면 `FaceSDF`에 직접 그린 마스크를 지정합니다. 머리카락 전용 투영 그림자는 지원하지 않습니다.

</details>

<details>
<summary>외곽선이 끊기거나 반투명 면이 겹칠 때</summary>

- **외곽선**은 슬롯별 오버레이로 뒷면을 확장합니다. `OutlineWidth`는 투시 카메라의 화면 픽셀 기준이며 `OutlineMaxWidth`는 실제 확장 거리의 상한입니다. 기본 상한은 2 cm입니다.
- **모서리**가 갈라지는 볼록한 소품은 `OutlineFromPivot`을 1에 가깝게, 오목한 물체는 0에 가깝게 조정합니다. 열린 메시나 먼 피사체에서는 선이 끊기거나 얇아질 수 있습니다.
- **반투명**은 텍스처 알파와 `Opacity`를 곱합니다. 피부와 겹친 면의 얼룩은 `ContactFade`로 줄입니다. 기본값은 0.01 cm입니다. 겹친 면의 정렬, 굴절, 색 투과, 특수 합성은 원본과 다를 수 있습니다.
- **그림자**가 검게 보이면 스카이 라이트의 실시간 캡처와 간접광을 확인합니다. 조명 프리셋은 태양 광원 각도 0.35도, 스카이 라이트 강도 1.35를 사용합니다.

</details>

## VRM과 자동화

VRM 파일을 가져올 때는 [VRM4U](https://github.com/ruyo/VRM4U)를 별도로 설치합니다.
가져온 캐릭터를 레벨에 놓고 **Stylize selected actors**를 실행합니다.
민툰은 UE 슬롯의 블렌드 모드, 색상, 텍스처, 양면 설정과 마스크 임계값을 읽습니다.
MToon 전용 셰이드·림·맷캡 텍스처는 자동 변환하지 않습니다.

<details>
<summary>기존 프로젝트 이전과 Python으로 에셋 경로 지정하기</summary>

UE 5.8 프로젝트는 사본을 UE 5.9에서 엽니다. 플러그인을 교체할 때 이전 `init_unreal.py`와 빌드 파일이
새 설치 폴더에 남지 않도록 합니다. 프로젝트의 `Content`에 저장한 에셋은 보존합니다.

처음 스타일을 적용하면 `/Game/MinToon/Style`에 공용 에셋 15개를 만듭니다.
이전 버전의 라이브러리가 있거나 원본 UV·재질이 바뀌었다면 원본 재질이 연결된 액터를 선택합니다.
에디터 블루프린트의 **Stylize Actor** 노드에서 **Root**를 `/Game/MinToonV1`처럼 새 경로로 지정합니다.
경로는 `/Game/` 아래에 영문, 숫자, 밑줄을 사용합니다. 재질을 따로 편집할 액터는 폴더명이 겹치지 않도록 이름을 구분합니다.

Python Editor Script Plugin을 켰다면 콘솔에서도 같은 C++ 기능을 호출할 수 있습니다.

```python
import unreal
from mintoon import apply_lighting_preset, stylize_actor

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for actor in actors.get_selected_level_actors():
    stylize_actor(actor, "/Game/MinToonV1")
```

`part="Hair"`로 파트를 직접 지정하거나 `outline=False`로 외곽선을 생략할 수 있습니다.
레벨 조명까지 바꾸려면 `apply_lighting_preset()`을 실행합니다.

</details>

## 검증 결과

2026년 12월 13일, Windows 11 · UE 5.9.0(CL 61469031) · DX12 · SM6 환경에서 확인했습니다.
다른 플랫폼과 엔진 버전은 아직 검증하지 않았습니다.

| 항목 | 결과 |
| --- | --- |
| 독립 설치 | Python을 끄고 VRM4U 없이 메뉴 3개를 실행했습니다. 최종 ZIP으로 교체한 뒤 저장된 에셋 20개를 다시 열었습니다. |
| UE 에디터 | C++ 모듈을 빌드하고 로드한 뒤 재질 컴파일, 마스크, 반투명, 외곽선, 실행 취소 등 스모크 테스트 10개를 통과했습니다. |
| VRM4U | 패치를 적용한 UE 5.9용 VRM4U에서 `AI.Toolsets.VRM4U` 테스트 11개가 통과했습니다. |
| 캐릭터와 배경 | VRM 2개와 배경 소품 8개를 여섯 시점에서 확인했습니다. 실행 취소 후 46개 에셋이 유지됐고, 다시 실행하자 17개 슬롯의 연결이 복원됐습니다. |
| 얼굴과 반투명 | 광원 방향에 따라 양쪽 볼의 그늘이 바뀌었습니다. 얼굴 마스크 2개와 반투명 슬롯 5개를 검사하고 안경 너머 눈동자와 목 주변의 겹친 면을 확인했습니다. |
| 실내 Lumen | 발광 패널만 있는 방에서 확산 간접광을 켜자 검게 보이던 구와 상자에 각각 주황빛과 푸른빛이 나타났습니다. |
| 시퀀서와 MRQ | 카메라 이동, 태양 회전, 표정과 동작을 담은 8초 시퀀스를 1280×720, 24 fps로 렌더링했습니다. 총 192프레임을 출력했습니다. |
| Win64 Development | 837개 패키지의 쿠킹 결과는 오류 0건, 경고 0건입니다. 기본·VRM·모션·Lumen 맵 4개를 패키지에서 실행하고 캡처했습니다. |
| Python | 모의 API를 포함한 소스 단위 테스트 18개가 통과했습니다. |

**엔진 로그**에는 에디터 시작 시 `LogAutomationTest`의 `Condition failed`가 14건 기록됐습니다.
민툰과 VRM4U가 없는 빈 프로젝트에서도 같은 현상이 발생했습니다.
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

종료 코드 `0`과 로그의 `Ran 10 tests`, `OK`, `MinToon native asset checks passed`를 확인합니다.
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

프레임은 `Tests/Project/Saved/MinToonMotion`에 저장됩니다. 네 맵을 패키징할 때는 에디터가 생성한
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
`-ExecCmds="HighResShot 1280x720"`을 전달하면 `MinToonValidation/Saved/Screenshots`에 실행 화면이 저장됩니다.

</details>

## 다음 단계

실제 제작 장면에서 캐릭터별 얼굴 마스크를 다듬고 시퀀서의 연기, 카메라 구도와 조명을 조정합니다.

## 라이선스

민툰의 배포 라이선스는 아직 정해지지 않았습니다. VRM4U와 사용자가 가져온 모델에는 각 원본의 이용 조건이 적용됩니다.
