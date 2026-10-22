# Greyhaven 리소스 적용

## 교체 전 기준점

`740cc83` — 다섯 마을 확장 및 주민 행동·검 공격 통합.
소스·문서 25개 파일만 커밋했으며 IDE/빌드 산출물은 제외했다.

## 실행 경로

제공된 `resource/Greyhaven_Starter/exports/*.glb`를 오프라인으로 렌더링하여
`runtime/world.atlas`와 `runtime/world.rgba`에 저장한다. 게임 시작 때 한 번 읽어
단일 RGBA8 텍스처로 업로드하며 게임 실행 중 Blender, GLB 파싱, 모델 재생성을 하지 않는다.
아틀라스는 3072×3072, 프레임당 192×192이고 약 36MiB다.
리소스가 없으면 초기화 실패와 콘솔 오류를 표시한다. 실행 제목은 `[리소스 v5]`다.

현재 엔진의 2.5D 설계에 맞춘 **프리렌더링 스프라이트** 방식이다.
실시간 3D GLB 렌더러/본 스키닝/PBR 렌더러를 추가한 것은 아니다.
Blender Workbench의 재질 색상·입체 음영을 사용하며 원본 PBR 노멀/러프니스 맵은
게임에서 실시간 계산하지 않는다. 사람·동물은 원본 Walk 클립을 4방향×4프레임으로
샘플링한다. Idle/Run/Attack 등 모든 원본 클립을 이식한 것은 아니다.

## 표시와 배치

- 플레이어와 주민: Human_7H. 기존 주민의 시뮬레이션 위치와 작업 동선을 유지한다.
- 마을 집: 기초·바닥·문·벽·창·박공지붕·굴뚝을 조립해 한 스프라이트로 캐싱한다.
  기존 2m 내외 충돌 footprint를 유지하며 집 옆에 상자/통을 배치한다.
- 자연: 참나무/침엽수 혼합, 석회암 바위, 검은 갈대, 검은 결정.
- 길/바닥: 자갈/습한 흙/이끼 지형 GLB의 쿼터뷰 표시.
- 무기: Weapon_Sword를 기존 부채꼴 범위 판정과 휘두르기 회전에 연결한다.
- 사냥터: 같은 아틀라스의 사람·동물·나무·바위·전리품을 공유하고 짚 침대를 배치한다.
- 호수 물결·등불/야영지 불꽃, UI, 그림자와 타격 궤적은 셰이더/기본 도형을 유지한다.
  이들은 교체 대상 메시가 아니라 효과·인터페이스다.

제공되지 않은 멧돼지/슬라임 외형은 Tiger, 텐트 외형은 작은 조립식 건물로 대체했다.
게임의 원래 이름·드롭·AI와 외형 종은 아직 일치하지 않는 항목이 있다.
아동 체형과 NPC별 의상 변형은 별도 아트 작업이 필요하다.

## 배칭과 프로파일링

기존 Batch 셰이더에 리소스 샘플링 분기만 추가한다. 글꼴은 texture unit 0,
리소스 아틀라스는 unit 1을 사용하므로 모델마다 텍스처 전환이나 draw call을 추가하지 않는다.
Actor 정렬, 피격 투명도, 기존 정적 지형 청크 캐싱을 유지한다.
프로파일 키: `resources.load_atlas`, `resources.atlas_bytes`, `resources.frames`,
`resources.sprite_submissions`. 실제 FPS·GPU 시간은 게임 실행 후 확인해야 한다.

## 재생성과 검증

```powershell
& 'C:/Program Files/Blender Foundation/Blender 5.2/blender.exe' --background --python resource/Greyhaven_Starter/source/bake_game_atlas.py
node --test resource/Greyhaven_Starter/source/test_game_atlas.cjs
node --test SimpleGame/Monitor/model.test.cjs
```

원본 GLB를 수정하면 위 명령으로 캐시를 갱신한다. 자동 재베이크는 하지 않는다.
게임 배포 시 `resource/Greyhaven_Starter/runtime`을 함께 제공해야 한다.
빌드·게임 화면 확인은 사용자가 수행하는 기존 방침을 따른다.
