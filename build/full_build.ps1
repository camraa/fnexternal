# full rebuild script: compile all TUs then link
$root = 'C:\Users\camra\Desktop\fnext'
$vcvars = 'F:\Apps\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat'
$ml64 = 'F:\Apps\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.52.37025\bin\Hostx64\x64\ml64.exe'
Set-Location (Join-Path $root 'camra-external')

$cpps = @(
  'entrypoint.cpp',
  'core\core.cpp','core\cache\cache.cpp','core\drawing\drawing.cpp',
  'core\features\features.cpp','core\features\aimbot\aimbot.cpp',
  'core\features\esp\esp.cpp','core\features\esp\esp_frame.cpp',
  'core\features\radar\radar.cpp','core\features\raycast\raycast.cpp',
  'core\features\triggerbot\triggerbot.cpp','core\features\world\world.cpp',
  'core\input\controller.cpp','core\input\gui_input.cpp',
  'core\overlay\overlay.cpp','core\overlay\interface\interface.cpp',
  'core\sdk\sdk.cpp','launcher\launcher.cpp',
  'utils\encryption\encryption.cpp','utils\logging\logging.cpp',
  'utils\gamepath\gamepath.cpp',
  'vendor\config\config.cpp','vendor\driver\driver.cpp',
  'vendor\kdmapper\intel_driver.cpp','vendor\kdmapper\kdmapper.cpp',
  'vendor\kdmapper\portable_executable.cpp','vendor\kdmapper\service.cpp',
  'vendor\kdmapper\utils.cpp',
  'vendor\camra\api\driver_um_lib.cpp','vendor\camra\pdb_offsets.cpp',
  'vendor\imgui\imgui.cpp','vendor\imgui\imgui_draw.cpp',
  'vendor\imgui\imgui_tables.cpp','vendor\imgui\imgui_widgets.cpp',
  'vendor\imgui\backend\imgui_impl_dx11.cpp','vendor\imgui\backend\imgui_impl_win32.cpp',
  'vendor\icons\icons_data.cpp'
)

$objDir = Join-Path $root 'build\obj\x64\Release'
$cmdline = 'cl /nologo /c /W3 /O2 /GS- /std:c++20 /MT /D NDEBUG /D _CONSOLE /D KDLIBMODE /D _CRT_SECURE_NO_WARNINGS /D NOMINMAX /D IMGUI_IMPL_WIN32_DISABLE_GAMEPAD /D CAMRA_POLICY_SEED=0x6D2B79F5u /I. /Icore /Icore\sdk /Ivendor\camra /Ivendor\camra\api /Ivendor\kdmapper\include /Ivendor\imgui /Ivendor\imgui\backend /Fo:' + $objDir + '\ ' + ($cpps -join ' ')

$compileCmd = '"' + $vcvars + '" >nul && ' + $cmdline
$out = cmd /c $compileCmd 2>&1
$errors = $out | Select-String -Pattern '(?i)error C|erreur C' | Select-Object -First 10
if ($errors) { $errors | ForEach-Object { Write-Output $_.Line }; exit 1 }
Write-Output 'COMPILE OK'

# MASM assembly for NMI trampoline helpers
$asmCmd = '"' + $ml64 + '" /c /nologo /Fo "' + $objDir + '\nmi_restoring_assembly.obj" vendor\camra\api\nmi_restoring_assembly.asm'
$asmOut = cmd /c $asmCmd 2>&1
$asmErrors = $asmOut | Select-String -Pattern '(?i)error|A20' | Select-Object -First 10
if ($asmErrors) { $asmErrors | ForEach-Object { Write-Output $_.Line }; exit 1 }
Write-Output 'ASM OK'

$objs = (Get-ChildItem $objDir -Filter *.obj | ForEach-Object { $_.FullName }) -join ' '
$outExe = Join-Path $root 'dist\Release\camra.exe'
$linkLine = 'link /nologo /OUT:"' + $outExe + '" /SUBSYSTEM:WINDOWS /MACHINE:X64 /MANIFEST:EMBED ' + $objs + ' d3d11.lib dwmapi.lib winhttp.lib windowscodecs.lib dinput8.lib dxguid.lib xinput.lib ntdll.lib wevtapi.lib advapi32.lib version.lib shell32.lib ole32.lib libcmt.lib'

$linkCmd = '"' + $vcvars + '" >nul && ' + $linkLine
$lout = cmd /c $linkCmd 2>&1
$lerrors = $lout | Select-String -Pattern '(?i)LNK|erreur LNK' | Select-Object -First 12
if ($lerrors) { $lerrors | ForEach-Object { Write-Output $_.Line }; exit 1 }
Write-Output 'LINK OK'

# Embed our full manifest (requireAdministrator + identity + compatibility) via mt.exe.
$manifestFile = Join-Path $root 'build\camra_app.manifest'
$mtCmd = '"' + $vcvars + '" >nul && mt.exe -nologo -manifest "' + $manifestFile + '" -outputresource:"' + $outExe + '";#1'
$mout = cmd /c $mtCmd 2>&1
$merrors = $mout | Select-String -Pattern '(?i)error|failed|LNK|erreur' | Select-Object -First 5
if ($merrors) { $merrors | ForEach-Object { Write-Output $_.Line }; Write-Output 'MT FAILED'; exit 1 }
Write-Output 'MANIFEST EMBEDDED'

if (Test-Path $outExe) { Write-Output ('camra.exe ' + (Get-Item $outExe).Length + ' bytes') }
Write-Output 'BUILD DONE'
