# GLFW 전환 및 빌드

Windows 10/11, Visual Studio 2022의 C++ 데스크톱 개발 도구와 Windows SDK를 사용한다.
게임의 GDI 한글 글리프 아틀라스와 Winsock 모니터 서버는 Windows를 요구한다.
폰트는 Windows 기본 맑은 고딕을 사용하며 기존 글리프 캐시와 배칭을 유지한다.

GLFW 3.4 공식 소스(7b6aead9fb88b3623e3b3725ebb42670cbe4c579)와 GLEW 2.2.0
소스 및 일치하는 헤더를 Dependencies에 포함했다. 초기 소스 준비 이후 빌드에는
네트워크가 필요하지 않다. GLFW 라이선스는 Dependencies/glfw/LICENSE.md,
GLEW 라이선스는 glew.c 및 glew.h의 원문에 포함되어 있다.
GLFW, GLEW 및 MSVC 런타임은 정적으로 링크한다. 그래픽 드라이버의 OpenGL 3.3 지원이 필요하다.

기존 SimpleGame.sln은 Debug/Release 및 Win32/x64 구성에서 의존성 C 소스를 함께 컴파일한다.
Visual Studio F5 작업 디렉터리는 실행파일 폴더이며, 빌드가 필요한 에셋을 자동 복사한다.
실행할 때도 자신의 실행파일 폴더를 작업 디렉터리로 설정한다.

CMake 3.21 이상으로도 빌드할 수 있다.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
```

CMake는 실행파일 옆에 Shaders, Monitor, resource/Greyhaven_Starter/runtime을 복사한다.
실행파일이 있는 폴더를 작업 디렉터리로 실행한다. Cache와 Logs는 실행 중 생성된다.

입력은 키 반복을 무시하고 기존 WASD/F/E/Space 및 기능키를 전달한다.
포커스를 잃으면 눌린 키를 해제한다. 클릭 좌표는 창 좌표에서 framebuffer 좌표로
변환해 고해상도 화면에서도 조준 좌표를 맞춘다.
시뮬레이션/렌더 주기는 기존 16ms 예약 방식과 dt 상한 50ms를 유지한다.
대기 중 glfwWaitEventsTimeout을 사용하고 swap interval은 0이다.
성능·영상 동일 여부는 동일한 장면의 기존 프로파일 로그 및 실제 화면으로 비교해야 한다.

이 PC에서 Visual Studio Debug/Release x64 및 Debug x86 빌드와 시스템 DLL만 참조함을 확인했다.
기존 C4244 및 Debug 링크 LNK4075 경고는 남아 있다.
Visual Studio 내장 CMake는 컴파일러/도구 탐색 중 오류 설명 없이 종료되어,
CMake 구성과 빌드의 완료 여부는 검증하지 못했다.
