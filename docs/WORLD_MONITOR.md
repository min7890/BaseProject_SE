# 로컬 월드 모니터

작성일: 2026-10-12

## 실행

1. 기존처럼 게임을 빌드하고 실행한다. 실행 작업 디렉터리는 `SimpleGame`으로 맞춘다. 기존 `Shaders`, 새 `Monitor` 폴더가 모두 이 경로에 있다.
2. 게임에서 **F5**를 누르거나 브라우저에서 `http://127.0.0.1:8765/`를 연다.
3. 별도 브라우저 창은 대시보드의 **새 창으로 열기** 버튼으로 연다.
4. 바로 별도 창으로 열려면 프로젝트 루트에서 다음 명령을 사용할 수도 있다. 설치된 Edge 또는 Chrome을 사용한다.

```powershell
powershell -File .\SimpleGame\Monitor\OpenMonitor.ps1
```

별도 웹 서버 설치, Node.js, Python, 인터넷 연결은 게임 모니터 실행에 필요하지 않다.
게임 실행 중에 C++의 로컬 HTTP 서버가 HTML과 JSON을 제공한다. 게임 종료 시 서버도 종료된다.
Node.js는 아래 개발용 테스트를 실행할 때만 사용한다.

기본 포트를 사용할 수 없으면 콘솔에 오류가 표시되고 게임은 계속 실행한다.
다른 포트는 게임 실행 전에 환경 변수로 설정한다.

```powershell
$env:RPG_MONITOR_PORT = "8766"
# 같은 환경에서 게임을 실행한 뒤:
powershell -File .\SimpleGame\Monitor\OpenMonitor.ps1 -Port 8766
```

이 경우 주소도 `http://127.0.0.1:8766/`다. 브라우저 열기만으로 게임이 실행되는 것은 아니다.
F5는 기본 브라우저를 열기 때문에 기존 브라우저 설정에 따라 새 탭으로 열릴 수 있다.
별도 창 버튼이나 실행 스크립트를 사용하면 별도 창을 요청한다.

## 화면

- 지역 선택: 전체, 튜토리얼, 레벨 1.
- 개체 집계: NPC 등록 수, 등장 NPC 수, 살아 있는 몬스터, 살아 있는 야생동물, 마을 수.
- 마을·거점: 이름, 등록 인구, 분위기, 성향, 소문, 진행·정지 여부.
- 개체 상태: 이름, ID, 지역, 역할, 상태, 체력, 위치, 활성·등장 여부.
- NPC 개인 성향: 사교적·신중함·근면함·실리적. 마을의 플레이어에 대한 태도와 별개다.
- 플레이어 HP/최대 HP는 모든 씬에서 공유한다. 상세 JSON의 mana/max_mana도 같은 상태를 나타낸다.
- 종류 선택: NPC, 몬스터, 야생동물, 플레이어.
- 이름·역할·상태·ID 검색.
- 개체 선택 시 해당 개체의 JSON을 표시.
- JSON 저장: 현재 전체 스냅샷을 파일로 다운로드.
- JSON 불러오기: 저장된 스냅샷을 읽는 오프라인 모드.
- 실시간 연결: 오프라인 모드를 종료하고 상태 수신 재개.

HTML 파일을 직접 열 때는 `SimpleGame/Monitor/index.html`을 연다.
이 경우 저장된 JSON을 불러오는 기능은 사용할 수 있으나 실시간 연결은 위 로컬 HTTP 주소에서 사용한다.
화면에는 샘플 NPC나 가상의 실시간 측정값을 넣지 않는다.

## 현재 데이터의 의미

### NPC와 개체

튜토리얼의 일반 주민과 엘리아·아렌을 NPC에 포함한다. 플레이어, 몬스터, 야생동물은 별도 종류다.
현재 레벨 1에는 주민 NPC가 없으므로 해당 지역의 NPC 수는 0으로 표시한다.

- 일반 주민: 출근·직업 활동·장터 교류·마을 간 왕래·피격·사망과 실제 월드 위치.
- 엘리아: 동생을 기다리는 중 또는 구출 완료.
- 아렌: 실종·미발견, 호숫가 대기, 플레이어 동행, 귀환 완료.
- 레벨 1 몬스터: 배회, 추격, 공격 준비, 넉백, 사망·재생성 대기.
- 튜토리얼 몬스터: 추격, 넉백, 사망.
- 야생동물: 활동, 넉백, 사망.
- 플레이어: 이동·활동, 공격, 넉백, 인벤토리·일시정지 등.

주민은 직업별 체력·공격력·방어력과 개인 재화를 가진다. 엘리아·아렌은 공격으로부터 보호한다.
현재 사회 시스템은 [VILLAGE_SOCIETY.md](VILLAGE_SOCIETY.md)를,
주민 공격은 [NPC_PK_AND_CHAOS.md](NPC_PK_AND_CHAOS.md)를 참고한다.
없는 값을 체력 100으로 만들어 표시하지 않는다.
사망한 몬스터의 체력 표시는 0으로 제한하며, 공격 판정이나 실제 게임 체력 변수는 변경하지 않는다.

NPC 등록 수에는 아직 찾지 못한 아렌도 포함한다. 등장 수는 활성·생존·등장 상태를 만족하는 NPC 수다.
이는 카메라 안의 개체 수나 플레이어가 직접 만난 NPC 수가 아니다.
`visible`은 Actor의 논리적인 표시 가능 상태이며 화면 경계 컬링 결과는 아니다.

### 마을 상태

현재 마을은 회암 마을·잿불 들녘·솔바람 고개 세 곳이다.
중앙 야영지는 `camp` 종류의 거점이며 마을 수에서 제외한다.

- 인구: 해당 거점에 소속된 활성·생존 주민 Actor의 등록 수. 주민 명부 기준이므로 마을 밖에 있는 아렌도 포함한다.
- 분위기·소문: 마을별 주민 피해와 실제 NPC 간 전달된 소문.
- 야영지 분위기: 기존 안전 구역 규칙에서 가져온 설명.
- 회암 마을 성향: 누적 주민 피해에 따른 플레이어 경계·불신·적대 태도.
  혼란도(0~100), 주민 사망 수, 주민 피격 횟수도 표시한다.
  주민 피해가 있으면 분위기·소문에 반영되며 퀘스트 완료로 초기화되지 않는다.
  사냥터 거점의 사회 성향은 **미구현**이다.

마을 상태의 근거를 `state_source`로 함께 전송한다.
`derived_from_quest`는 퀘스트 기반, `scene_rule`은 씬 규칙 기반이다.
`autonomous_society`는 실제 노동·구매·교역·소문 교환 상태를 뜻한다.
마을 금고·물자·거래 수와 주민 소지금·능력치·목적지·소문을 함께 제공한다.

### 비활성 지역

F2에서도 튜토리얼 주민의 사회 활동은 계속되므로 세 마을은 “진행 중”으로 표시한다.
비활성 튜토리얼의 전투·퀘스트와 비활성 레벨 1은 업데이트가 멈춘다.
브라우저는 양쪽 씬 상태를 보여주며 비활성 레벨 1에는 “시뮬레이션 정지”를 표시한다.
레벨 1의 인벤토리를 열어 게임 업데이트가 멈춘 경우에도 정지 상태를 표시한다.
전체 집계는 두 씬에 등록된 개체의 합이며 현재 활성 씬의 화면 내 개체 수와 다르다.

## JSON 수신 방식

- HTTP **GET** `/api/state`.
- 응답은 `application/json; charset=utf-8`.
- 게임 스레드에서 0.5초 간격으로 상태를 수집·직렬화한다.
- 브라우저는 1초 간격으로 요청한다. 요청 완료 후 다음 요청을 예약하며 중복 요청을 쌓지 않는다.
- 푸시/WebSocket 방식은 이번 구현 범위에 포함하지 않는다.
- 브라우저는 `session + sequence`로 새 상태를 구분한다.
- 같은 순번이 약 3.5초 이상 유지되면 갱신 지연을 표시한다.
- 요청 실패·JSON 오류 시 마지막 화면을 유지하면서 오류를 표시한다.
- 게임이 처음 상태를 보내기 전에는 `{"schema_version":1,"type":"waiting"}` 응답을 보낼 수 있다.
- HTTP는 조회 전용이며 게임 상태 변경 API를 제공하지 않는다.
- 서버는 `127.0.0.1`에만 바인딩한다. 외부 인터넷 서비스가 아니다.

### 최상위 형식

```json
{
  "schema_version": 1,
  "type": "world_snapshot",
  "session": "실행 세션 ID",
  "sequence": 1,
  "generated_at_ms": 0,
  "publish_interval_ms": 500,
  "active_scene": "tutorial",
  "transport": {
    "requests_total": 0,
    "errors_total": 0
  },
  "scenes": []
}
```

위 JSON은 필드 설명용이다. 실제 스냅샷은 활성 씬이 포함된 `scenes` 목록을 가져야 한다.
`generated_at_ms`는 Unix epoch 기준 밀리초다. `session`은 실행마다 달라진다.
개체 ID는 `씬 ID:런타임 Actor ID`다. 씬 간 ID 충돌을 피하지만 영구 세이브 ID는 아니다.

### 씬 필드

| 필드 | 의미 |
| --- | --- |
| id, name | 씬 ID와 한국어 이름 |
| active | 현재 선택된 씬 여부 |
| paused | 비활성 씬 또는 인벤토리로 시뮬레이션이 멈췄는지 |
| objective | 현재 퀘스트·레벨 목적 |
| counts | 종류별 등록·등장·생존 수 |
| settlements | 마을·야영지 목록 |
| entities | NPC·몬스터·야생동물·플레이어 목록 |

`counts`: `npc_total`, `npc_present`, `monster_total`, `monster_alive`, `wildlife_total`, `wildlife_alive`.
죽은 몬스터도 Actor가 남아 있으면 등록 수에 포함하지만 살아 있는 수에는 포함하지 않는다.
일반 야생동물은 몬스터 수와 별도로 집계한다.

### 마을·거점 필드

`id`, `name`, `kind`, `population`, `population_source`, `mood`, `disposition`, `state_source`, `rumors`.

`population_source = registered_actors`는 현재 배치된 주민 명부 기준이라는 뜻이다.
소문은 문자열 목록이다. 실제 사회 시뮬레이션을 추가하면 출처·전파율 등의 필드를 버전 관리해 확장할 수 있다.

### 개체 필드

`id`, `name`, `kind`, `role`, `state`, `settlement_id`,
`health`, `max_health`, `alive`, `active`, `present`, `visible`, `knocked_back`, `position.x`, `position.y`.

종류: `npc`, `monster`, `wildlife`, `player`.
아직 없는 체력 값과 유효하지 않은 위치 값은 `null`로 전송한다.
UI는 JSON 형식·타입·배열 크기·ID 중복을 검사하고 데이터 문자열을 텍스트로 표시한다.

## 스레드와 성능

게임 객체는 **게임 스레드에서만** 읽는다.
HTTP 작업 스레드는 직렬화된 JSON 문자열 복사본과 시작 시 로드한 HTML 자원만 사용한다.
따라서 HTTP 요청 중 ActorCollection이나 SceneGraph를 직접 순회하지 않는다.

- 상태 스냅샷은 최신 값 한 개만 보관한다. 미처리 메시지 큐를 계속 늘리지 않는다.
- 브라우저를 닫아도 게임이 켜져 있는 동안 0.5초 간격 계측은 유지한다.
- 파일을 매 요청마다 읽지 않으며 HTML 자원은 서버 시작 때 로드한다.
- 로컬 HTTP 처리는 작업 스레드에서 순차적으로 진행한다.
- 느린 클라이언트는 수신·송신 타임아웃으로 제한한다.
- 여러 브라우저 창을 열면 요청 처리 대기가 늘 수 있다. 이 서버는 소수의 로컬 모니터용이다.
- 정상 종료에서 작업 스레드를 합류하므로 진행 중 요청에 따라 약간의 종료 대기가 생길 수 있다.
- 데이터 복사 때 짧은 mutex 비용이 있다.

기존 프로파일 로그에 추가한 항목:

| 항목 | 의미 |
| --- | --- |
| monitor.capture_total | 두 씬 수집과 발행의 CPU 시간 |
| monitor.capture_tutorial | 튜토리얼 상태 수집 시간 |
| monitor.capture_level1 | 레벨 1 상태 수집 시간 |
| monitor.serialize_publish | JSON 직렬화·최신 상태 교체 시간 |
| monitor_enabled | 시작 성공 여부 |
| monitor_snapshot_bytes | 최신 JSON의 바이트 수 |
| monitor_requests_total | HTTP 요청 처리 누계 |
| monitor_transport_errors_total | HTTP 전송·소켓 오류 누계 |

CPU 시간은 기존 프로파일처럼 하위 구간을 포함하므로 구간들을 중복 합산하지 않는다.
HTTP 오류 누계는 상태 발행 시점에 반영되며 로그와 화면에서 실시간으로 완전히 같은 순간을 보장하지 않는다.

## 추가된 파일

- `SimpleGame/WorldMonitor.h/.cpp`: 스냅샷 데이터, JSON 직렬화, 로컬 HTTP 서버.
- `SimpleGame/Monitor/index.html`: 화면.
- `SimpleGame/Monitor/style.css`: 스타일.
- `SimpleGame/Monitor/model.js`: 메시지 검증·검색·집계.
- `SimpleGame/Monitor/app.js`: JSON 수신, 렌더링, 가져오기·저장.
- `SimpleGame/Monitor/OpenMonitor.ps1`: 별도 브라우저 창 열기.
- `SimpleGame/Monitor/model.test.cjs`: 데이터 처리 테스트.

기존 씬에 `CaptureMonitor()`를 추가하고 `SimpleGame.cpp`에서 수집·서버 생명주기·F5를 연결했다.
Visual Studio 프로젝트와 필터에 새 C++ 파일과 HTML 자원을 등록했다.

## 확인

개발용 데이터 테스트:

```powershell
node --test .\SimpleGame\Monitor\model.test.cjs
```

확인한 범위: JSON 모델 테스트 6개, JavaScript 문법, C++ 포맷, 프로젝트 XML 등록, 실행 스크립트 문법.
게임 빌드·게임 실행·실제 브라우저 화면 검증은 수행하지 않았다.

사용자가 실행 후 확인할 항목:

- F5 접속, 별도 창, F1/F2 변경 및 비활성 표시.
- NPC 배회 위치, 아렌 구조 단계, 마을 소문 변화.
- 몬스터 사망·재생성·넉백 상태와 수량.
- 인벤토리 일시정지 중 HTTP 상태 수신 유지.
- JSON 저장·불러오기·실시간 재개.
- 게임 종료 및 프레임 업데이트 중단 시 연결 상태 변화.
- 모니터 창을 여러 개 열었을 때 기존 프로파일로 게임 측 계측 비용 비교.
