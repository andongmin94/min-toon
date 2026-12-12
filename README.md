# 민툰 · MinToon

**Stock Unreal. Native toon materials. No engine patches.**

런처판 Unreal Engine 5.9를 수정하지 않고, 엔진의 Substrate Toon BSDF·Toon Profile로
캐릭터(VRM 포함)와 배경을 같은 툰 스타일로 맞추는 에디터 저작 플러그인이다.
제품 이름은 **민툰 / MinToon**, 저장소 이름은 **min-toon**이다.
MooaToon의 포크가 아니며, 해당 프로젝트의 코드·셰이더·에셋을 포함하지 않는다.

> **개발 버전 · UE 5.9 전용.** 검증한 환경과 범위는 아래 "검증과 현재 상태"에 기록한다.
> 다른 플랫폼과 Lumen의 실제 효과는 아직 확인하지 않았다. MooaToon과 동급 화질을 주장하지 않는다.

## 현재 구현

Python 에디터 플러그인이다. C++ 모듈·엔진 소스·셰이더 변경이 없고, 결과물은 엔진 기본
에셋(Toon Profile, Material, Material Instance)이라 게임 실행에 MinToon 코드가 필요 없다.

**Tools > MinToon** 메뉴:

| 메뉴 | 하는 일 |
| --- | --- |
| Create starter materials | `/Game/MinToon`에 `TP_MinToon`·`M_MinToon`·`MI_MinToon` 한 벌 생성 (덮어쓰지 않음) |
| Stylize selected actors | 선택한 액터의 메시 컴포넌트에 툰 재질과 외곽선을 적용 |
| Apply lighting preset | 태양·Sky Atmosphere·Sky Light·Height Fog·Post Process를 추가하거나 조정 |

**스타일 라이브러리** (`/Game/MinToon/Style`, 처음 Stylize할 때 한 번 생성):

| 파트 | 용도 | 특징 |
| --- | --- | --- |
| Body | 피부·옷 | 2단 램프, 붉은 기 도는 그림자, 작은 하이라이트 |
| Face | 얼굴·눈·입 | 명암 경계를 크게 뒤로 밀어 얼굴 대부분이 밝게 유지 |
| Hair | 머리카락 | 2단 램프, 넓은 하이라이트 띠, 강한 림라이트 |
| Background | 배경 정적 메시 | 2단 램프, 푸른 그림자, 간접광 비중 큼, 외곽선은 피벗 방향 확장 |

파트마다 Toon Profile(확산·반사 램프, 간접광 배율, 그림자를 램프에 포함)과 부모 머티리얼
(`BaseColorTexture` × `BaseColor`, Roughness, Specular, Anisotropy, Fresnel 림라이트, Emissive,
알파 마스크)을 만든다. 외곽선은 메시 컴포넌트의 **슬롯별 Overlay Material**
(`MaterialSlotsOverlayMaterial`)로 붙는 inverted hull(`M_MinToon_Outline`, 파트별 인스턴스)이다.
슬롯마다 외곽선 인스턴스를 따로 만들어 파트별 두께를 쓰고, 마스크 슬롯은 원본 텍스처 알파로
외곽선도 잘라 투명한 안경알·머리카락 틈에 검은 껍질이 생기지 않는다. 두께(`OutlineWidth`)는 카메라 5 m 기준 cm이고
카메라 거리에 비례해 0.5~4배로 바뀌어 화면 두께가 비슷하게 유지된다. `OutlineFromPivot`이 1이면
노멀 대신 오브젝트 피벗에서 바깥 방향으로 밀어, 상자처럼 노멀이 갈라진 볼록 메시도 끊기지 않는다
(배경 기본값 1, 캐릭터 0). `OutlineDepthBias`(기본 1 cm)만큼 껍질을 카메라 반대쪽으로 밀어,
피부 바로 밑의 겹친 면(VRoid 입·턱 안쪽)이 검은 얼룩으로 비치지 않게 한다.

**Stylize 동작:** 스켈레탈 메시는 머티리얼 슬롯 이름으로 Face/Hair/Body를 고르고(VRoid·VRM
이름 규칙), 스태틱 메시는 Background를 쓴다. 기존 재질에서 알베도 텍스처와 색
(`mtoon_tex_MainTex`, `gltf_tex_diffuse`, `BaseColor` 등, 없으면 처음 쓰는 sRGB 텍스처),
반투명·마스크 여부, 양면 여부를 읽어 `/Game/MinToon/Instances/<액터>`에 인스턴스를 만든다.
**메시 에셋은 수정하지 않고** 레벨의 컴포넌트 재질·오버레이만 바꾸므로 레벨을 저장해야 유지된다.

## 설치와 사용

1. 저장소 폴더를 프로젝트의 `Plugins/MinToon`으로 복사한다
   (`MyProject/Plugins/MinToon/MinToon.uplugin`). 설치에는 `MinToon.uplugin`과 `Content`만 필요하다.
2. UE 5.9 Plugins 창에서 MinToon을 켜고 재시작한다. 의존 플러그인은
   **Python Editor Script Plugin**, **Editor Scripting Utilities**다.
3. Project Settings > Rendering에서 **Substrate**와 **Blendable GBuffer**를 켜고 재시작한다.
   도구는 렌더링 설정을 바꾸지 않으며, 꺼져 있으면 오류 대화상자를 띄운다.
4. 레벨에서 캐릭터·배경 액터를 선택하고 **Tools > MinToon > Stylize selected actors**.
5. **Tools > MinToon > Apply lighting preset**. 그림자 영역은 직접광을 받지 않고 Sky Light만
   받으므로(Toon BSDF 동작) 레벨에 Sky Light가 있어야 그림자가 검게 뭉개지지 않는다.
6. 레벨을 저장한다. 세부 조정은 `/Game/MinToon/Style`의 `TP_MinToon_*`(램프·간접광)과
   각 인스턴스(툰 프로필·색·림·외곽선 두께)에서 한다.

**5.8 프로젝트 이전** 시 기존 에셋을 보존하려면 프로젝트 사본을 5.9로 연다.
5.9에서 새로 만드는 부모 재질은 `Substrate Toon Profile Parameter` 노드를 Toon BSDF의
`Toon Profile` 입력에 연결한다. 인스턴스에서는 `MinToon` 그룹의 `ToonProfile`을 바꿀 수 있다.
기존 스타일 라이브러리는 자동으로 다시 만들지 않는다. 원본 재질이 적용된 액터에
`stylize_actor(actor, "/Game/MinToon59")`처럼 새 경로를 지정하면 기존 에셋과 분리해서 생성한다.

**VRM 캐릭터:** VRM 가져오기는 MinToon 범위 밖이며 [VRM4U](https://github.com/ruyo/VRM4U)
(MIT, 별도 설치)를 쓴다. [공식 릴리스](https://github.com/ruyo/VRM4U/releases/tag/v1.2026.12.11)에서
엔진 버전에 맞는 `VRM4U_5_9_20261211.zip`을 선택한다. 5.8용 바이너리가 있으면 폴더째 교체한다.
VRM4U로 가져온 스켈레탈 메시를 레벨에 놓고 4번을 실행하면 MToon
텍스처를 이어받은 MinToon 재질로 바뀐다. 반투명 MToon 재질은 마스크(alpha cut)로 바뀐다.

Python 콘솔에서도 같은 기능을 쓸 수 있다.

```python
import unreal
from mintoon import apply_lighting_preset, stylize_actor

for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_selected_level_actors():
    stylize_actor(actor, "/Game/MinToon")          # part="Hair" 등으로 강제 지정 가능
apply_lighting_preset()
```

**애니메이션·Sequencer:** MinToon 재질은 엔진 기본 재질이라 Level Sequence·Movie Render Queue에
별도 설정 없이 쓴다. `Tests/create_motion_scene.py`가 예시다. 엔진 템플릿 마네킹 애니메이션을
IK Rig 자동 리타겟(`IKRigController.apply_auto_generated_retarget_definition`,
`IKRetargetBatchOperation.run_batch_retarget`)으로 VRM에 옮기고, 태양 회전·카메라 궤도/돌리를
키로 넣은 시퀀스와 MRQ 설정을 만든다. 리타겟한 동작에는 VRoid 모프 이름(`Fcl_EYE_Close`,
`Fcl_ALL_Angry`, `Fcl_ALL_Joy`, `Fcl_MTH_A`)으로 표정 커브를 넣고, 스켈레톤 커브 메타데이터에
모프 타깃 표시를 켠다. 맵에는 자동 재생·반복하는 Level Sequence Actor를 두어 게임 실행에서도 돈다.
MinToon 재질은 `Used with Morph Targets`를 켜 둔다. 이 플래그가 없으면 표정 모프가 렌더에서 빠진다. 렌더할 때는 Sky Light 실시간 캡처가 채워지도록 워밍업
프레임(엔진 64, 렌더 32)을 두고, 외곽선 깜박임을 보려고 모션 블러를 끈다.

## 검증과 현재 상태

Windows 11에서 런처판 UE 5.9.0(CL 61469031)과 VRM4U 5.9(2026-12-11 릴리스)를 사용했다.

| 검증 | 2026-12-12 결과 |
| --- | --- |
| Python 소스 검사 | 단위 테스트 18개 통과. 일부는 Unreal API를 모의 실행한다. |
| 에디터·재질 (`Tests/unreal_smoke.py`) | MinToon·VRM4U 로드, 엔진 테스트 6개 통과. 재질을 컴파일하고 인스턴스의 `ToonProfile` 값, 파트별 램프, 원본 텍스처·색·마스크·양면 설정, 슬롯별 외곽선과 덮어쓰기 방지를 검사했다. |
| 검증 장면·VRM | 기본 검증 맵과 VRM 맵을 새로 저장했다. VRM 캐릭터 7개 슬롯에 재질과 외곽선을 적용하고 배경 8개 및 조명 프리셋을 배치했다. |
| 애니메이션·Sequencer | 마네킹 동작 3개를 VRM에 리타겟하고 카메라·조명·표정이 변하는 시퀀스를 생성했다. MRQ에서 1280×720, 24 fps, 8초 분량의 PNG 192장을 출력했다. |
| 화면 확인 | 대기·공격·조깅 장면의 표본 프레임에서 캐릭터와 배경의 셀 명암·외곽선, 그림자, 안경 너머의 얼굴, 웃음과 입 모양 변화를 확인했다. |
| Win64 Development 패키징 | 설치 형태 복사본에서 UAT BuildCookRun 성공. 761개 패키지를 쿠킹했고 오류 0건, 경고 1건이 기록됐다. |
| 패키지 실행 | 기본 검증·VRM·모션 맵 모두 실행 로그에 오류 없이 종료됐다. 세 맵의 캡처와 모션 맵의 시퀀스 자동 재생 및 카메라 전환을 확인했다. |
| 5.9에서 미검증 | 메뉴 직접 클릭, 두 번째 VRM, Lumen의 실제 기여, 반투명 툰 재질, Win64 외 플랫폼 |

VRM4U 시작 시 `AI.Toolsets.VRM4U` 테스트 등록 오류가 기록됐다. VRM을 가져올 때 일부 표정 커브가
중복됐다는 경고가, 쿠킹 중에는 `POSE_face`와 원본 애니메이션 `A_face`가 일치하지 않는다는 경고가 나왔다.
시퀀스의 표정은 리타겟한 동작에 직접 넣은 모프 커브로 확인했다. 가져온 얼굴 포즈 에셋 자체는 검증하지 않았다.

### 알려진 한계

- **그림자 = Sky Light.** Toon BSDF는 그림자 속에 직접광을 주지 않는다. Sky Light가 없거나
  캡처가 갱신되지 않으면 그림자가 0(검정)이 된다.
- 램프는 그림자 단계를 하나만 둔다. 부드러운 그림자 경계가 램프 입력을 0~1로 쓸고 지나가므로,
  중간 톤을 넣으면 드리운 그림자 둘레에 띠가 생긴다(이전 3단 배경 램프에서 확인 후 제거).
- 캐릭터 외곽선은 노멀 방향 확장이라 노멀이 갈라진 하드 엣지 캐릭터 메시는 끊길 수 있다.
  피벗 방향 확장은 볼록한 배경 소품에만 맞다. 깊이 바이어스 때문에 1 cm 안쪽으로 붙은 물체 사이의
  외곽선은 보이지 않는다.
- 얼굴 그림자는 램프 위치로만 조절한다(대부분 밝게 유지). 빛 방향을 따르는 얼굴 SDF 그림자는
  모델별 그림자 텍스처를 그려야 해서 넣지 않았다. 헤어 그림자 투영도 없다.
- 반투명 재질은 마스크로 바뀐다. 깃털처럼 부드러운 알파 가장자리는 계단 모양으로 잘린다.
  MToon의 shade 텍스처·rim 텍스처·matcap은 쓰지 않는다.

## 검증 절차

검증 프로젝트 `Tests/Project/MinToonValidation.uproject`는 `AdditionalPluginDirectories: ../..`로
이 checkout을 직접 참조한다. 생성 콘텐츠(`Tests/Project/Content`), 로그·캡처·패키지
(`Tests/Project/Saved`), 로컬 서드파티 플러그인(`Tests/Project/Plugins`)은 Git에서 제외한다.
`DefaultEngine.ini`가 Substrate·Blendable GBuffer와 검증 맵을 지정한다.
`DefaultGame.ini`에는 기본 검증 맵이 등록돼 있다. 아래 패키징 명령은 세 맵을 모두 지정한다.
AndroidFileServer는 꺼 두었다(켜 두면 에디터가 매 실행 무작위 토큰을 설정 파일에 쓴다).

Unreal 없이 하는 소스 검사:

```sh
python -m compileall -q Content/Python Tests
python -m unittest discover -s Tests -p 'test_*.py' -v
```

UE 검사(PowerShell, 저장소 루트). `unittest` 출력은 stderr라 로그에 `LogPython: Error:`가 붙지만
판정은 마지막 `Ran N tests`·`OK`로 한다.

```powershell
$Repo = (Get-Location).Path
$Engine = Join-Path $env:USERPROFILE 'Epic Games\UE_5.9'   # 런처에서 선택한 설치 경로
$Project = Join-Path $Repo 'Tests\Project\MinToonValidation.uproject'
$Cmd = "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"

& $Cmd $Project "-ExecutePythonScript=$Repo\Tests\unreal_smoke.py" -unattended -nosplash -log
& $Cmd $Project "-ExecutePythonScript=$Repo\Tests\create_validation_scene.py" -unattended -nosplash -log
$env:MINTOON_VRM = 'C:\path\to\character.vrm'   # VRM4U를 Tests/Project/Plugins/VRM4U에 설치한 뒤
& $Cmd $Project "-ExecutePythonScript=$Repo\Tests\create_vrm_scene.py" -unattended -nosplash -log
```

장면 스크립트는 출력 폴더가 이미 있거나 저장 안 된 변경이 있으면 아무것도 하지 않고 멈춘다.
다시 만들려면 에디터를 닫고 해당 검증용 출력 폴더(`MinToonValidation`, `MinToonVRM`,
`MinToonMotion`)를 `Tests/Project/Content` 밖으로 옮긴다. VRM을 바꿀 때는 모션 맵도 다시 만든다.

화면 캡처는 GUI 에디터가 필요하다. `-ExecutePythonScript`는 스크립트가 끝나면 바로 종료하므로
`-ExecCmds`로 실행하고, 백그라운드 창도 렌더링하도록 CPU 절약을 끈다(꺼야 Sky Light가 갱신된다).

```powershell
$env:MINTOON_MAP = '/Game/MinToonVRM/L_MinToonVRM'
& "$Engine\Engine\Binaries\Win64\UnrealEditor.exe" $Project "-ExecCmds=py $($Repo.Replace('\','/'))/Tests/capture_views.py" `
  '-ini:EditorSettings:[/Script/UnrealEd.EditorPerformanceSettings]:bThrottleCPUWhenNotForeground=False'
```

뷰포트 캡처 PNG는 `Tests/Project/Saved/MinToonCaptures`에 저장된다.

애니메이션 렌더는 VRM 장면을 만든 뒤 엔진 템플릿 마네킹을 검증 프로젝트로 복사하고
(`Templates/TemplateResources/High/Characters/Content/Mannequins` →
`Tests/Project/Content/Characters/Mannequins`), `MovieRenderPipeline` 플러그인(검증 프로젝트에서
켜 둠)으로 명령줄 렌더한다. Git Bash에서는 `/Game/...` 인자가 Windows 경로로 바뀌므로
PowerShell에서 실행한다.

```powershell
& $Cmd $Project "-ExecutePythonScript=$Repo\Tests\create_motion_scene.py" -unattended -nosplash -log
& "$Engine\Engine\Binaries\Win64\UnrealEditor.exe" $Project /Game/MinToonMotion/L_MinToonMotion -game `
  -LevelSequence=/Game/MinToonMotion/LS_MinToonMotion -MoviePipelineConfig=/Game/MinToonMotion/MRQ_MinToonMotion `
  -RenderOffscreen -unattended -nosplash -NoLoadingScreen
```

프레임은 `Tests/Project/Saved/MinToonMotion/MinToonMotion.0000.png`부터 저장된다. 시퀀스 바인딩은
맵 패키지 경로를 저장하므로, 스크립트는 VRM 맵을 먼저 새 이름으로 저장하고 그 사본에서 바인딩한다.

**패키징은 설치 형태로 한다.** UnrealBuildTool은 `AdditionalPluginDirectories`의 *하위 폴더*에서만
플러그인을 찾으므로, 코드 플러그인(VRM4U)이 있어 빌드가 필요하면 `../..`(플러그인 폴더 자체)를
찾지 못하고 실패한다. 장면을 만든 검증 프로젝트를 임시 폴더(`$Copy`)로 복사한다.
`Saved`·`Intermediate`는 제외하고 에디터가 생성한 `Config/DefaultInput.ini`는 포함한다.
이 파일을 빼면 패키지 실행 시 Enhanced Input에서 플레이어 입력 오류가 발생한다.
`MinToon.uplugin`과 `Content`를 복사본의 `Plugins/MinToon`에 넣고 복사본의 `.uproject`에서만
`AdditionalPluginDirectories`를 지운다.

```powershell
& "$Engine\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Copy\MinToonValidation.uproject" -noP4 `
  -platform=Win64 -clientconfig=Development -build -cook -stage -pak -package -archive `
  "-archivedirectory=$Repo\Tests\Project\Saved\UE59\Packaged" `
  "-map=/Game/MinToonValidation/L_MinToonValidation+/Game/MinToonVRM/L_MinToonVRM+/Game/MinToonMotion/L_MinToonMotion"
```

패키지 exe에 맵 경로와 `-ExecCmds="HighResShot 1280x720"`을 주면 실행 화면이
`Tests/Project/Saved/UE59/Packaged/Windows/MinToonValidation/Saved/Screenshots`에 저장된다. 맵에는 PlayerStart가 없어
엔진 기본 폰(구)이 원점에 보인다.

## 다음 단계

1. 5.9 에디터에서 `Tools > MinToon` 메뉴 세 개를 직접 눌러 확인한다.
2. 모델별 그림자 텍스처가 준비되면 Face 재질에 얼굴 SDF 그림자 옵션을 추가한다.
3. Lumen 효과는 메시 거리장을 켠 실내 장면에서, 다른 플랫폼은 필요할 때 같은 절차로 확인한다.

## 저장소

공개 저장소는 [andongmin94/min-toon](https://github.com/andongmin94/min-toon)이며,
기본 브랜치는 `main`이다. `MinToon.uplugin`은 저장소 루트에 있다.

## 라이선스와 참고

배포 라이선스는 아직 지정하지 않았다. 소유자가 선택하기 전 MIT/Apache 등의 라이선스를
임의로 붙이지 않는다. 이 저장소는 Epic 엔진 소스나 다른 프로젝트의 에셋을 배포하지 않는다.

참고 자료

- [UE 5.8 release notes — Substrate NPR Shading](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-8-release-notes?lang=en-US)
- [Substrate Toon BSDF C++ reference](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UMaterialExpressionSubstrateToon-?lang=en-US)
- [Substrate Toon BSDF Python reference](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/MaterialExpressionSubstrateToonBSDF)
- [Toon Profile factory](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/ToonProfileFactory)
- [Toon Profile asset](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/ToonProfile)
- [ToonProfile / native settings](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/ToonProfileStruct)
- [MaterialEditingLibrary](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/MaterialEditingLibrary)
- [RecompileMaterial — compiler error return value](https://dev.epicgames.com/documentation/unreal-engine/API/Editor/MaterialEditor/UMaterialEditingLibrary/RecompileMaterial)
- [MaterialProperty / Front Material](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/MaterialProperty.html)
- [Python initialization from a plugin](https://dev.epicgames.com/documentation/unreal-engine/scripting-the-unreal-editor-using-python?lang=en-US)
- [ToolMenuEntry owner](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/ToolMenuEntry)
- [ToolMenuOwner](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/ToolMenuOwner)
- [Unregister Owner by Name](https://dev.epicgames.com/documentation/unreal-engine/BlueprintAPI/ToolMenus/UnregisterOwnerbyName)
- [EditorLoadingAndSavingUtils — map creation, dirty packages and saving](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/EditorLoadingAndSavingUtils)
- [EditorActorSubsystem — scene actors](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/EditorActorSubsystem)
- [UnrealEditorSubsystem — viewport camera](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/UnrealEditorSubsystem)
- [CameraActor — Player 0 activation](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/CameraActor)
- [FProjectDescriptor — AdditionalPluginDirectories](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Projects/FProjectDescriptor)
- [Configuration files — rendering settings and GameDefaultMap](https://dev.epicgames.com/documentation/unreal-engine/configuration-files-in-unreal-engine?lang=en-US)
- [MeshComponent — Overlay Material](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/MeshComponent)
- [MeshComponent — MaterialSlotsOverlayMaterial](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/MeshComponent)
- [IKRetargetBatchOperation](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/IKRetargetBatchOperation)
- [Movie Render Queue command line rendering](https://dev.epicgames.com/documentation/unreal-engine/rendering-high-quality-frames-with-movie-render-queue-in-unreal-engine)
- [AutomationLibrary — TakeHighResScreenshot](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/AutomationLibrary)
- [Build operations — UAT BuildCookRun](https://dev.epicgames.com/documentation/unreal-engine/build-operations-cooking-packaging-deploying-and-running-projects-in-unreal-engine?lang=en-US)
