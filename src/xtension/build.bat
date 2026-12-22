@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul 2>nul
cd /d "%~dp0"
set O=..\build\release
set DEF=
if "%1"=="test" (
  set O=..\build\test
  set DEF=/DXTJP_TEST
)
if not exist %O% mkdir %O%
set MH=minhook\src\buffer.c minhook\src\hook.c minhook\src\trampoline.c minhook\src\hde\hde32.c
rc /nologo /fo %O%\xtjp.res xtjp.rc || exit /b 1
cl /nologo /O2 /MT /W3 /utf-8 /LD /D_CRT_SECURE_NO_WARNINGS %DEF% /Fo%O%\ proxy.c xtjp.c text.c font.c title.c ui.c dd.c subs.c test.c %MH% %O%\xtjp.res /Fe%O%\winmm.dll /link /DEF:winmm.def kernel32.lib user32.lib gdi32.lib || exit /b 1
echo BUILD OK
