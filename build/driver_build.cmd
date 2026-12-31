call "F:\Apps\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "C:\Users\camra\Desktop\fnext\driver"
cl /nologo /c /W3 /O2 /GS- /std:c++20 /D_AMD64_ /DAMD64 /D_KERNEL_MODE /DNTSTRSAFE_LIB /I. /I"F:\Windows Kits\10\Include\10.0.26100.0\km" /I"F:\Windows Kits\10\Include\10.0.26100.0\shared" /I"F:\Windows Kits\10\Include\10.0.26100.0\um" /Fo"C:\Users\camra\Desktop\fnext\build\driver\obj\Release\\" DrvSrc.cpp SsdtHook.cpp CallbackHandler.cpp Utility.cpp
