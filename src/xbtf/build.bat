@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
cd /d "%~dp0"
set O=..\build\release
set OUT=..\build\winmm.dll
set DEF=
if "%1"=="test" (
  set O=..\build\test
  set OUT=..\build\test\winmm.dll
  set DEF=/DXJP_TEST
)
if not exist ..\build mkdir ..\build
if not exist %O% mkdir %O%
set MH=minhook\src\buffer.c minhook\src\hook.c minhook\src\trampoline.c minhook\src\hde\hde32.c
if exist xjp.rc (rc /nologo /fo %O%\xjp.res xjp.rc || exit /b 1) else (echo. > nul)
set RES=
if exist %O%\xjp.res set RES=%O%\xjp.res
cl /nologo /O2 /MT /W3 /utf-8 /LD /D_CRT_SECURE_NO_WARNINGS %DEF% /Fo%O%\ proxy.c xjp.c text.c font.c win.c sub.c menu.c test.c %MH% %RES% /Fe%OUT% /link /DEF:winmm.def kernel32.lib user32.lib gdi32.lib dxguid.lib || exit /b 1
