# 재의 계보 — 캐릭터 외형 및 전투 v3

얼굴과 머리카락을 새로 만들고, 옷과 장화를 둥글게 다듬은 NPC 전용 버전입니다. 약 3등신 비율, 에르디아의 의상과 상징, 기존 NPC 조합은 유지했습니다. 검·방패·활·지팡이도 기존 손 위치를 기준으로 새로 모델링했습니다. 환경과 동물은 기존 팩을 사용합니다.

- `Erdia_Rounded_Characters_v3.blend`: 모델링과 리깅 원본. 처음 열면 캐릭터 4명 비교 씬이 표시됩니다.
- `Previews/Erdia_v3_Lineup.png`: 외형 미리보기.
- `Previews/Natural_Faces.png`: 여섯 NPC의 얼굴 비교. 눈동자는 돌출 메시 대신 평평한 눈 표면에 내장 텍스처로 표현했습니다.
- `Previews/Combat_Weapons.gif`, `Combat_Reactions.gif`, `Combat_Ready.gif`: 무기별 동작, 피격·회피, 대기 루프.
- `Exports/NPC_Parts/`: 스킨 파츠 42개. 기존 메시 ID, 슬롯 인덱스 및 33개 본의 이름·바인드 포즈를 유지합니다.
- `Exports/NPC_Presets/`: 조립된 NPC 6명. 각 GLB에 기존 이동 12개와 장비에 맞는 전투 클립이 들어 있습니다.

전투 클립은 원본에서 `NPC_npc_sera`, `NPC_npc_varkan`, `NPC_npc_elad` 등의 씬을 선택하고 Action Editor에서 `AN_ER_NPC_Common_01_` 접두사가 붙은 이름을 고르면 됩니다. 세라의 활시위는 활 메시의 Shape Key Action `AN_ER_BowString_Draw`를 같은 프레임 범위로 함께 재생합니다. 세라의 GLB에서는 시위와 리그가 이미 하나의 `BowDrawRelease` 클립으로 묶여 있습니다.

| 클립 | 내용 |
| --- | --- |
| `CombatReady_Sword` / `CombatReady_Bow` / `CombatReady_Staff` | 장비별 전투 대기 루프 |
| `SwordSlash`, `SwordFollowUp` | 베기와 반대 방향으로 되베기 |
| `ShieldGuard` | 방패 들기, 버티기, 내리기 |
| `BowDrawRelease` | 시위 잡기, 당기기, 놓기 |
| `StaffCast` | 준비, 전방 시전, 회수 |
| `HitReact`, `DodgeBack` | 피격 반응, 뒤로 피하기 |

24fps이며 전투 클립의 루트는 제자리입니다. 게임에서의 회피 이동량·타격 판정·발사체·효과는 에셋에 포함되지 않습니다. `Data/animation_catalog.json`의 `markers_frames`는 타격과 발사 등 주요 포즈의 Blender 프레임 번호(시작 1)입니다. 게임 이벤트는 적용 작업에서 연결합니다.

파츠를 조립할 때 기존과 같이 하나의 공용 스켈레톤에 묶습니다. `Data/part_indices.json` 및 `npc_presets.json`은 기존 슬롯·NPC 조합을 유지하며, `material_palettes.json`에는 v3 재질과 조립 GLB에서 사용한 재질 배치가 들어 있습니다.

공용 머리 파츠는 두 종을 유지합니다. 조립 GLB 6개에는 인물별 볼·턱 폭, 눈매·눈썹·입 모양을 굳힌 얼굴을 넣었습니다. 눈은 인물마다 개방 높이, 눈꼬리 각도, 윗눈꺼풀의 곡선 정점, 홍채와 동공 크기가 다릅니다. 마렌의 안경도 해당 조합의 얼굴에 포함됩니다. `Data/face_profiles.json`에서 구분할 수 있으며, 기존 인덱스에 추가 슬롯을 만들지 않았습니다. Blender에서 눈의 재질을 보려면 Material Preview 또는 Solid의 Texture 색상 모드를 사용합니다.

Blender에서 22개 클립의 정수·반 프레임 1,518개를 샘플링해 로브와 장화 교차, 대기 루프 경계, 고정 발과 활시위 그립을 확인했습니다. 파츠·조립 GLB의 스킨 및 클립을 검사했고, 세라·바르칸·엘라드 GLB를 Blender로 다시 가져와 대표 전투 동작을 확인했습니다. 게임 코드 변경, 빌드, 게임에서의 재생은 이 작업 범위에 포함되지 않습니다.
