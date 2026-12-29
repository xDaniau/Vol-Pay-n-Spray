@echo off
cd /d "%~dp0"
set "PATH=%PATH%;C:\Program Files (x86)\Microsoft Visual Studio\Installer"
call "C:\Program Files (x86)\Microsoft Visual Studio\2019\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
lib /nologo /def:ViceHook.def /machine:x64 /out:ViceHook.lib || exit /b 1
cl /nologo /std:c++17 /utf-8 /O2 /MT /W4 /EHsc /DNOMINMAX /DWIN32_LEAN_AND_MEAN /LD vol_pay_n_spray.cpp ViceHook.lib /Fe:VolPayNSpray.asi || exit /b 1
dumpbin /nologo /dependents /imports:ViceHook.dll VolPayNSpray.asi
