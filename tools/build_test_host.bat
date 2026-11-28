@echo off
call "B:\Visual Studio\cache\VC\Auxiliary\Build\vcvars32.bat" >nul
cl /nologo /EHsc /MT /utf-8 tools\test_host.cpp /Fe:build\test_host.exe /link /BASE:0x400000 /FIXED /DYNAMICBASE:NO /SUBSYSTEM:CONSOLE
