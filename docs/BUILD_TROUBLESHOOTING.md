# 빌드 파일 매핑 잠금 오류

## 확인된 원인 범위

MSB6003 메시지는 CL.exe를 실행할 수 없다고 표시하지만 실제 스택을 함께 봐야 한다.
이번 로그는 CanonicalTrackedInputFiles.SaveTlog → CL.ComputeOutOfDateSources에서 실패했다.
이전 로그에는 CanonicalTrackedOutputFiles.SaveTlog와 LevelOne.obj 쓰기 실패도 있었다.
이는 컴파일러 실행 파일 부재를 입증하는 로그가 아니라, 빌드 추적 파일 및 오브젝트를
쓰는 과정에서 Windows의 파일 매핑 잠금 오류가 발생한 기록이다.
어떤 프로세스가 파일을 매핑하고 있는지는 이 로그만으로 확정할 수 없다.

## 적용한 조치

SimpleGame.vcxproj의 IntDir을 다음 위치로 옮겼다.

    $(LOCALAPPDATA)\BaseProject_SE\Intermediate\$(ProjectName)\$(Platform)\$(Configuration)\

예를 들어 현재 사용자 x64 Debug 중간 산출물은 다음 폴더에 생성한다.

    C:\Users\hyunk\AppData\Local\BaseProject_SE\Intermediate\SimpleGame\x64\Debug\

LOCALAPPDATA가 있는 Windows 환경에서 모든 플랫폼/구성에 적용한다.
구성별로 중간 폴더를 분리하고, 기존 OneDrive 프로젝트 안의 잠긴 .tlog/.obj를 재사용하지 않는다.
중간 산출물은 새 위치에서 다시 생성하므로 다음 빌드는 전체 컴파일 시간이 필요할 수 있다.
기존 폴더를 삭제하거나 프로세스를 강제 종료하지 않는다.
실행 파일 출력 폴더와 게임의 셰이더·캐시·모니터링 상대 경로 설정은 유지한다.
후속 수정부터 실행 파일 이름은 SimpleGameWorld.exe이며,
변경 반영을 구분할 수 있게 창 제목에 [마을·검 v4]와 콘솔 빌드 리비전을 표시한다.

## 사용자 실행 순서

1. 진행 중인 빌드를 중지한다.
2. Visual Studio에서 프로젝트 외부 변경 알림이 뜨면 다시 로드한다.
3. 프로젝트 속성의 구성 속성 → 일반 → 중간 디렉터리가 새 로컬 경로인지 확인한다.
4. 솔루션 다시 빌드를 실행한다.

동일 프로젝트를 여러 Visual Studio/MSBuild에서 동시에 빌드하지 않는다.
새 경로에서도 오류가 나면 최신 로그의 파일 경로와 실패 스택을 확인해야 한다.
같은 .tlog 잠금인지 실행 파일/PDB 등 다른 파일 잠금인지 구분한다.
게임 빌드와 실행은 사용자가 수행한다.
