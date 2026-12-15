Fox And Rose — Windows 빌드 안내

1. 준비
   Visual Studio의 C++ 데스크톱 개발 워크로드와 Windows 10 또는 11 SDK를 설치한다.
   그래픽 드라이버는 OpenGL 3.3 Core 이상을 지원해야 한다.
   Git으로 복제할 때 Git LFS를 설치하고 저장소 루트에서 git lfs pull을 실행한다.
   Resources\FAR_LowPoly_Kit의 .far 파일 5개가 실제 바이너리인지 확인한다.
   소스와 LFS 리소스가 모두 있으면 빌드 중 인터넷 연결은 필요 없다.

2. 빌드
   루트의 FoxAndRose.sln을 연다. x64 Release를 권장하며 x86과 Debug도 지원한다.
   Visual Studio 개발자 명령 프롬프트에서는 저장소 루트에서 다음 명령을 실행한다.

   msbuild FoxAndRose.sln /m /p:Configuration=Release /p:Platform=x64

   로컬 검증 환경은 Visual Studio 2026(v145)이다. 프로젝트는 VS 2022(v143),
   VS 2019(v142)용 도구 집합 선택도 포함한다. 게임은 Windows GDI, WinSock,
   Win32 API를 사용하므로 다른 운영체제에서 빌드하려면 별도 이식이 필요하다.

3. 실행과 배포
   x64\Release\Fox And Rose.exe를 실행한다. 배포할 때는 실행 파일과 같은 폴더의
   Resources, Shaders, Monitoring, Fonts, Licenses 폴더를 함께 복사한다.
   Cache는 최초 실행 시 생성된다. 모니터링은 로컬 브라우저에서 자동으로 열린다.
   GLFW, GLEW, MSVC 런타임은 정적 링크되므로 해당 DLL을 따로 복사하지 않는다.
   한글은 기존 맑은 고딕을 우선 사용하며, 한글 글리프가 없을 때 동봉한 나눔고딕을
   프로세스 안에서만 등록한다. 설치 권한은 필요 없다.

4. 포함 소스 및 라이선스
   Dependencies\GraphicsSources.props에서 Windows용 C 소스를 직접 빌드한다.
   GLFW 3.4 — Dependencies\glfw\LICENSE.md
   https://github.com/glfw/glfw/tree/3.4
   GLEW 2.2.0 — Dependencies\glew\LICENSE.txt
   https://github.com/nigels-com/glew/releases/tag/glew-2.2.0
   Nanum Gothic Regular — Fonts\OFL.txt
   https://github.com/google/fonts/tree/main/ofl/nanumgothic
