# GLFW 3.5.1

공식 [GLFW 3.5.1 Windows 배포본](https://github.com/glfw/glfw/releases/tag/3.5.1)의
`lib-vc2022`에서 가져온 DLL과 임포트 라이브러리, 공개 헤더, 라이선스를 포함한다.
기존 Visual Studio 솔루션은 `$(Platform)`에 맞는 파일을 선택한다.

| 경로 | 파일 |
| --- | --- |
| `include/GLFW/` | `glfw3.h`, `glfw3native.h` |
| `lib/Win32/`, `lib/x64/` | `glfw3dll.lib` |
| `bin/Win32/`, `bin/x64/` | `glfw3.dll` |

| 원본 배포 파일 | SHA-256 |
| --- | --- |
| `glfw-3.5.1.bin.WIN32.zip` | `47ee7ce5307e11f8515a2bb2d6ace6d88ffd6dbcd614b87da21969261f3d0ffe` |
| `glfw-3.5.1.bin.WIN64.zip` | `34c6766043e09ad9c6e88b5636a5f34d1f2857aae828768c5bf2016dc8821a93` |
