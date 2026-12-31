call "F:\Apps\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "C:\Users\camra\Desktop\fnext\driver"
link /nologo /DRIVER /ENTRY:DriversMaain /SUBSYSTEM:NATIVE /OUT:"C:\Users\camra\Desktop\fnext\build\driver\bin\camra_kd.sys" /LIBPATH:"F:\Windows Kits\10\Lib\10.0.26100.0\km\x64" "C:\Users\camra\Desktop\fnext\build\driver\obj\Release\DrvSrc.obj" "C:\Users\camra\Desktop\fnext\build\driver\obj\Release\SsdtHook.obj" "C:\Users\camra\Desktop\fnext\build\driver\obj\Release\CallbackHandler.obj" "C:\Users\camra\Desktop\fnext\build\driver\obj\Release\Utility.obj" ntoskrnl.lib hal.lib ntstrsafe.lib
if errorlevel 1 exit /b 1
signtool sign /v /fd SHA256 /f "C:\Users\camra\Desktop\fnext\build\driver\camra_test.pfx" /p "camra-test-6767" "C:\Users\camra\Desktop\fnext\build\driver\bin\camra_kd.sys"
if errorlevel 1 exit /b 1

