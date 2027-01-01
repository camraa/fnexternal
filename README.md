# camra

`camra` is a Windows x64 external for Fortnite built in C++20. It combines a small
kernel-mode driver (`camra.sys`) with a DirectX 11 / ImGui overlay application
(`camra.exe`) to provide ESP, aimbot, triggerbot, loot/world ESP, radar and
controller support.

> **Disclaimer** — This project is for educational / research purposes. Using it
> violates Epic Games' Terms of Service and can get your account banned. Use at
> your own risk.

> **Project status (Dec 2026):** Both loader paths have been verified live on
> Windows 10 19045. The service path was tested under test signing; the
> DSE-on kdmapper path was verified with test signing off (log
> `run-20261231-215436`): code-integrity rejection fell back to kdmapper, the
> vulnerable driver mapped `camra_kd.sys`, trace cleanup logged
> `PiDDBCacheTable Cleaned` + `MmUnloadedDrivers Cleaned`, PEAUTH answered and
> the Fortnite process was found from `F:\Epic Games\Fortnite`. The overlay
> render loop now starts after `workers started`, box ESP is on by default
> (including in the Frontend lobby), and the menu toggle key is Insert. The
> overlay first-frame `0xC0000005` crash (null Font Awesome merge font) is fixed
> in `1f6adb9`; since no icon font resource is embedded yet, menu buttons render
> short ASCII fallback labels (`CMB`, `VIS`, `LOOT`, …) (`68b7a39`). A standalone
> overlay smoke test (menu open/close, window resizes, shutdown) passes without
> crashing. EAC live detection/ban risk remains untested.

---

## Features

**Visuals / ESP**
- Box ESP (Full, Corner, 3D), filled boxes, rainbow mode, visible/invisible colors
- Skeleton ESP with optional joint dots
- Snaplines (bottom / middle / top anchor)
- Head ESP (dot + size), view lines, off-screen arrows
- Names, distance, level, kills, weapon + rarity, platform, rank
- Health / shield bars, ammo counter, weapon icon / weapon name
- Tags: bot, knocked (DBNO), team ID, team count
- Proximity warning ("player near") with configurable distance and color
- Visibility check modes: last render or raycast
- Draggable ESP layer (hold middle mouse button → drag), adjustable offsets
- Crosshair (cross / dot / ring)

**World / Loot ESP**
- Loot, chests, ammo boxes, vehicles, ammo, wood/stone/metal, rarities
  (common → mythic), weapon categories, consumables, backpacks, badges, traps,
  gift boxes, supply drops
- Distance / icon / name display modes, icon & text opacity, max distance

**Combat**
- Aimbot: smoothness, FOV, bone selection (single or multi-bone), target modes,
  prediction, switch delay, visibility filter, ignore bots / jumping, lock
  target, per-weapon-category profiles (rifle, shotgun, SMG, sniper, pistol,
  melee), FOV circle styles, target line / target dot
- Triggerbot: hotkey, always-on, delay, max distance, shotgun-only
- Raycast support for visibility checks

**Quality of life**
- Native controller support (XInput + DirectInput) with controller menu
  navigation, aim trigger and triggerbot bindings, press threshold
- Searchable menu (`Tab`) with keybind capture, favorites and profiles
- Config slots + named configs saved to `%APPDATA%\camra\`
- Spectator count + timer
- External overlay — nothing is injected into the game process

---

## How it works

### 1. Kernel driver (`driver/`)

`camra.sys` is a WDM driver that provides the memory read/write primitive used
by the user-mode app. It is not a game injector: all reads happen from kernel
mode on behalf of the app.

- It locates the `\Driver\PEAUTH` driver object, saves the original
  `IRP_MJ_FLUSH_BUFFERS` dispatch, and swaps in its own handler. This is the
  "legacy" channel used by the app.
- User-mode allocates a shared block and publishes a rendezvous in
  `HKLM\SOFTWARE\DexzCHECK` (`xx` = target PID, `xxx` = shared block pointer).
  The driver reads it lazily on the first transaction and reloads it if the
  process lookup fails (fixes stale state across runs).
- The app opens `\\.\PEAUTH` and calls `FlushFileBuffers()`. The hooked dispatch
  runs the request from the shared block, writes the result status back, and
  returns.
- Request types: read, write, protect, alloc, free, module base, main base,
  thread call, unhook, diagnostic, scrub, ping.
- Process memory access resolves the target CR3 with a validated physical
  memory walk (MZ/PE header check) and reads/writes through the PFN database.
- The driver keeps itself hidden in the driver list and scrubs its
  `MmUnloadedDrivers` trace. Unhooking restores the original PEAUTH dispatch.
- Two entry points are built from the same sources:
  - `DriverEntry` → `camra.sys` (loaded as a kernel service)
  - `DriversMaain` → `camra_kd.sys` (mapped by kdmapper; receives the
    allocation base and erases its own PE header)

### 2. User-mode app (`camra-external/`)

- **Startup:** `entrypoint.cpp` → `launcher::run()` → console → `core.start()`.
- **Loader (`vendor/camra/camra_loader.hpp`)** picks a path:
  1. **Service path (default):** extracts the embedded `camra.sys` to
     `%WINDIR%\System32\drivers\` under a random masquerade name
     (`wdf_*`, `ndis_*`, `acpi_*`, `hid_*`, `usb_*`), registers and starts it
     with `NtLoadDriver`, then probes the PEAUTH channel.
  2. **kdmapper fallback:** if registering or starting the service fails
     (for example code integrity rejects the image with
     `STATUS_INVALID_IMAGE_HASH` / `STATUS_IMAGE_CERT_REVOKED`) or
     `CAMRA_LOADER=kdmapper` is set, it writes the embedded vulnerable Intel
     driver (`iqvw64e.sys`) to a temp folder, starts it as a random `lnc*`
     service, maps `camra_kd.sys` into kernel memory, removes the vulnerable
     driver, and connects to the PEAUTH channel. Before unloading the
     vulnerable driver, upstream kdmapper's trace cleanup runs: the
     `PiDDBCacheTable` entry is deleted under `PiDDBLock` and the driver's
     `BaseDllName` length is cleared so `MmUnloadedDrivers` does not record
     the load (implemented, build-verified, and verified live on Win10 19045
     with test signing off).
- **Channel client (`vendor/driver/legacy.hpp`):** allocates the shared block,
  writes the registry rendezvous, opens `\\.\PEAUTH`, and exposes typed
  transactions. On exit it unhooks/cleans up traces.
- **Game discovery (`utils/gamepath/`):** finds the Fortnite install from Epic
  `.item` manifests or a ranked drive scan (newest game executable → newest
  install folder → non-system drive, so a moved install on `F:` beats a stale
  `C:` copy). Set `CAMRA_FORTNITE_PATH` to override. It then watches for
  `FortniteClient-Win64-Shipping.exe` (with window-owner retargeting for the
  shipping binary).
- **Runtime (`core/`):** resolves CR3 / image base through the channel, reads the
  SDK offsets to walk `GWorld` / `GObjects` / `GNames`, refreshes an entity
  cache, and runs the feature workers (ESP, aimbot, triggerbot, radar, world).
- **Overlay (`core/overlay/`):** its own layered, topmost, click-through DX11
  window (rare `RGB(1,0,1)` color-key transparency so black UI stays visible),
  rendering ImGui on top of the game
  without touching the game process. Input is captured with Raw Input while the
  menu is open. It no longer launches `osk.exe`, so no On-Screen Keyboard window
  is opened and no white window can be left behind if the app is killed. No
  Font Awesome icon blob is embedded in this build, so the icon merge is skipped
  (avoiding the first-frame `0xC0000005` crash from a null font blob) and menu
  icon buttons display short ASCII labels instead.

### 3. Offsets (`updated_offsets/`, `core/sdk/offsets.hpp`)

Fortnite offsets change every game update. The files are:

- `updated_offsets/Offsets.hpp` — the dump the current build was regenerated
  against (globals, class member offsets).
- `updated_offsets/HWIDR_fortnite_pack/` — the latest HWIDR Fortnite pack
  (build `++Fortnite+Release-44.10-CL-61568780`):
  - `Offsets.hpp` — curated offsets for the classes the cheat uses
  - `Decrypts/` — `GWorld.hpp`, `GObjects.hpp`, `GNames.hpp`, `FName.hpp`
    (44.10 cipher/decrypt constants)
  - `SDK/` — full C++ SDK headers (`sdk_classes.h`, `sdk_structs.h`,
    `sdk_functions.h`, `sdk_enums.h`, `sdk_blueprints.h`, `sdk_header.h`)
- `camra-external/core/sdk/offsets.hpp` — the offsets actually compiled into
  the app: globals, class offsets, `decode_world()` cipher, FName pool decrypt
  constants, GObjects sparse table accessors, plus debug/diagnostic fields.

---

## Requirements

**To run**
- Windows 10 / 11 x64
- Fortnite installed through the Epic Games Launcher
- Administrator account (the app manifest requests elevation)
- No other injector / overlay that hooks PEAUTH

**To build**
- Visual Studio 18 (2026) with the MSVC v145 x64 toolset, MASM (`ml64.exe`)
  and the matching Windows SDK — the build scripts are hard-coded for this
  toolchain; adjust paths for other versions
- Windows Driver Kit (WDK) 10.0.26100.0 kernel headers + libs
- `signtool.exe` and `mt.exe` (included with the Windows SDK)
- PowerShell 5+

---

## Setup (using the app)

There are two loader modes. Pick the one that matches what you need.

### Mode A — kdmapper fallback (intended for playing under EAC, DSE ON)

EAC refuses to run while test signing is enabled (`error 30007`), so live
gameplay requires normal driver signature enforcement. This is the intended
live path, but it has not been validated live under EAC yet (see project
status above).

1. Make sure test signing is off and reboot:
   ```powershell
   bcdedit /set testsigning off
   ```
   (Secure Boot may stay on in this mode.)
2. Stop EAC's kernel services **before** starting camra (run as administrator):
   ```powershell
   sc stop EasyAntiCheat_EOS
   sc stop EasyAntiCheat_EOSSys
   ```
3. Run `camra.exe` as administrator. With DSE on, the service image is rejected
   and the app automatically falls back to kdmapper. You can also force it:
   ```powershell
   $env:CAMRA_LOADER = "kdmapper"
   .\camra.exe
   ```
4. Wait until the console shows:
   ```
   [channel] probe ok=1 ...
   driver connection established (PEAUTH)
   fortnite install: ...\Fortnite
   waiting for target process...
   ```
5. Launch Fortnite. EAC starts with the game. Once the game process is found
   the app prints `target process found (pid: ...)`.
6. Enter the lobby, then click **OK** on the `"Press OK once in lobby!"` prompt
   so the app resolves the image base and starts the overlay. The menu opens
   on start (box ESP is enabled by default, including in the lobby).
7. Press **Insert** to toggle the menu open/closed.

> If the vulnerable driver fails to load with `0xC0000022`, EAC is still
> running — stop `EasyAntiCheat_EOS` / `EasyAntiCheat_EOSSys` (or close the
> game / Epic launcher) and retry.

### Mode B — service loader (test signing ON, dev / offline use)

1. Enable test signing and reboot (Secure Boot must be off):
   ```powershell
   bcdedit /set testsigning on
   ```
2. Trust the test signing certificate in the Local Machine store. The driver
   binaries embedded in the app are signed with the original test cert (stored
   as DER in `camra-external/vendor/camra/camra_test_cert.hpp`) and its private
   key is not shipped — so to sign/trust your own build, generate a cert and
   rebuild + re-embed the drivers:
   ```powershell
   powershell build\make_test_cert.ps1 -Trust   # elevated shell, creates + trusts build\driver\camra_test.{pfx,cer}
   ```
   See [Building from source](#building-from-source) for the driver rebuild
   order.
3. Run `camra.exe` as administrator. It extracts the embedded `camra.sys`,
   registers a random-named kernel service and starts it.
4. Same flow as mode A from step 4: wait for the PEAUTH channel, launch
   Fortnite, click OK in the lobby, press **Insert**.

> With test signing on, Fortnite/EAC will fail to launch with error `30007`.
> Use mode A for actual play.

---

## Using the menu

| Control | Action |
|---|---|
| **Insert** | Open / close the menu (also hides it from the overlay) |
| **Tab** | Focus the search box |
| **Enter** | Confirm / select |
| **Esc** | Clear search / close |
| **Gamepad Face Right** | Open menu when controller navigation is enabled |
| **Middle mouse drag** | Move the ESP layer (when "ESP drag" is on) |
| Click a key row | Capture a new keybind (keyboard or mouse buttons) |

Menu tabs: **Combat** (Aimbot, Triggerbot, FOV), **Visuals** (ESP modules,
Head ESP, Crosshair, ESP drag), **Loot** (World ESP, chests, items, rarities,
vehicles…), **Client** (controller, spectators, radar API), **Profiles**
(save / load / delete configs), **Favorites**, **Settings**.

### Config and logs

- Configs: `%APPDATA%\camra\config_1.ini` … `config_3.ini` and
  `config_<name>.ini`
- Logs: `logs\run-YYYYMMDD-HHMMSS.log` next to `camra.exe` (falls back to
  `%LOCALAPPDATA%\camra\logs\`)

---

## Building from source

The build scripts in `build/` are direct `cl` / `link` scripts (MSBuild is not
used). **They contain hard-coded absolute paths from the author's machine** —
adjust these before building:

| File | What to change |
|---|---|
| `build/driver_build.cmd` | `vcvars64.bat` path, WDK include paths (`F:\Windows Kits\10\Include\10.0.26100.0\...`), `cd` root |
| `build/driver_link.cmd` / `driver_link_kd.cmd` | `vcvars64.bat`, WDK lib path, project root, pfx path/password |
| `build/full_build.ps1` | `$root`, `$vcvars`, `$ml64` (path to `ml64.exe`) |
| `driver/embed_driver.ps1` | no changes — paths are relative to the script |
| `build/make_test_cert.ps1` | no changes (optional `-Trust` switch, custom password/subject) |

### 1. Test signing certificate

`build/driver/camra_test.pfx` (password `camra-test-6767`) is not committed.
Generate a fresh test cert and trust it with the helper script (elevated
PowerShell required for `-Trust`):

```powershell
powershell build\make_test_cert.ps1 -Trust
```

Or do the same steps by hand:

```powershell
# create a code-signing cert and export pfx + cer (paths match driver_link.cmd)
$cert = New-SelfSignedCertificate -Type CodeSigningCert `
  -Subject "CN=camra test signing" -CertStoreLocation Cert:\CurrentUser\My `
  -KeyExportPolicy Exportable -KeyLength 2048 -HashAlgorithm SHA256 `
  -NotAfter (Get-Date).AddYears(5)

$pw = ConvertTo-SecureString "camra-test-6767" -AsPlainText -Force
Export-PfxCertificate -Cert $cert -FilePath build\driver\camra_test.pfx -Password $pw
Export-Certificate  -Cert $cert -FilePath build\driver\camra_test.cer

# trust for test signing (needed on the machine that loads the service driver)
Import-Certificate -FilePath build\driver\camra_test.cer -CertStoreLocation Cert:\LocalMachine\Root
Import-Certificate -FilePath build\driver\camra_test.cer -CertStoreLocation Cert:\LocalMachine\TrustedPublisher
```

Both the script and the manual snippet use the same paths and password expected
by `driver_link.cmd` / `driver_link_kd.cmd`.

### 2. Build + embed driver

Order matters: **driver → link/sign → embed into headers → build app**.

```bat
build\driver_build.cmd
build\driver_link.cmd        :: -> build\driver\bin\camra.sys  (entry: DriverEntry)
build\driver_link_kd.cmd     :: -> build\driver\bin\camra_kd.sys (entry: DriversMaain)

powershell driver\embed_driver.ps1 -SysPath build\driver\bin\camra.sys -OutPath camra-external\vendor\camra\camra_driver.hpp
powershell driver\embed_driver.ps1 -SysPath build\driver\bin\camra_kd.sys -OutPath camra-external\vendor\camra\camra_driver_kd.hpp -Namespace camra_kd -Prefix driver
```

`embed_driver.ps1` also reads `build\driver\camra_test.cer` and regenerates
`camra-external\vendor\camra\camra_test_cert.hpp`.

### 3. Build the app

```powershell
powershell build\full_build.ps1
```

Output: `dist\Release\camra.exe` (x64, `/MT` static CRT, `requireAdministrator`
manifest embedded).

The embedded headers (`camra_driver.hpp`, `camra_driver_kd.hpp`,
`camra_test_cert.hpp`, `vendor/kdmapper/include/intel_driver_resource.hpp`)
are committed so the app can be built from a clean clone without rebuilding
the drivers first.

---

## Updating offsets after a Fortnite patch

1. Get a fresh dump for the new build (HWIDR pack or equivalent) and replace the
   files under `updated_offsets/`:
   - `Offsets.hpp` (class/global offsets)
   - `Decrypts/*.hpp` (`GWorld`, `GObjects`, `GNames`, `FName` constants)
2. Update `camra-external/core/sdk/offsets.hpp` from the new dump — at minimum:
   - globals (`GWorld`, `GEngine`, `GObjects`, `GNames`), world/object ciphers
     and RVAs (`gworld_rva`, `gobjects_*`, `decode_world()`)
   - FName pool/decrypt constants (`name_pool_blocks`, headers, keys)
   - class member offsets used by the SDK (`UWorld`, `ULevel`, `AFortPlayer*`,
     `AFortWeapon`, `UCharacterMovementComponent`, etc.)
3. Rebuild the app (`build\full_build.ps1`). The driver does not need a rebuild
   for offset-only changes (so the kdmapper path works without re-signing).
4. Test in the lobby: the log should print the resolved image base and entity
   counts; if the world/objects fail to resolve, re-check the cipher RVAs in
   `Decrypts/`.

---

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| EAC error `30007` ("cannot run if Driver Signature Enforcement has been disabled") | Test signing is on. Run `bcdedit /set testsigning off`, reboot, use the kdmapper path. |
| `intel_driver::Load failed: 0xC0000022` | EAC kernel driver is still loaded. `sc stop EasyAntiCheat_EOS` and `sc stop EasyAntiCheat_EOSSys` first, then start camra. |
| Service load fails with `STATUS_INVALID_IMAGE_HASH` | Expected with test signing off — the loader falls back to kdmapper automatically. With test signing on, make sure the test cert is trusted in LocalMachine Root / TrustedPublisher and the `.sys` is signed with it. |
| Console stuck at `waiting for target process...` | Start Fortnite; the app watches for `FortniteClient-Win64-Shipping.exe` and retries every 15 s. |
| `driver status unavailable` in the log | Normal after the first successful connection — the `SOFTWARE\DexzCHECK` key is cleaned up on success. |
| Menu doesn't open | Press **Insert**; make sure the overlay initialized (`[overlay] initialized (resolution: ...)` in the log and a `CamraOverlayWindow` window). Menu buttons show short text labels (`CMB`, `VIS`, `LOOT`, …) because no icon font is embedded — that is expected. |
| Crash / app exits right away | Check `logs\run-*.log` next to the exe (or in `%LOCALAPPDATA%\camra\logs`). A fatal error dialog also shows the exception code. `0xC0000005` on the first overlay frame was a null Font Awesome merge font, fixed in `1f6adb9` (rebuilt exe: 1,334,784 bytes with ASCII fallback labels from `68b7a39`). |
| Game update broke ESP/aimbot | Offsets are stale — see [Updating offsets](#updating-offsets-after-a-fortnite-patch). |

Driver status word (`HKLM\SOFTWARE\DexzCHECK\xx` before cleanup, logged as
`[channel] driver status=...`): bit0 PEAUTH object found, bit1 original saved,
bit2 dispatch swapped, bit3 hidden hook, bit4 all install paths failed, bit5
unhooked, bit6 cave trampoline, bit7 service-loaded.

---

## Project layout

```
build/                       direct build scripts + app manifest + test cert helper
driver/                      kernel driver sources (PEAUTH hijack, CR3 walk, scrub)
  DrvSrc.cpp                 DriverEntry (service) + DriversMaain (kdmapper)
  Utility.{h,cpp}            physical memory / CR3 / PFN / registry helpers
  CallbackHandler.{h,cpp}    PEAUTH wire protocol handlers
  CleanHook.h                PTE surgery, code caves, gadget installer
  SsdtHook.{h,cpp}           legacy ABI + trace scrub
  embed_driver.ps1           .sys/.cer -> C++ byte arrays
camra-external/              user-mode app (C++20, Win32 + DX11 + ImGui)
  entrypoint.cpp             WinMain + SEH boundary
  launcher/                  console setup + runtime auth flag
  core/
    core.cpp                 channel arbiter + worker topology
    cache/                   entity cache
    drawing/                 ESP primitives + weapon/vehicle icon classifiers
    features/                aimbot, esp, radar, raycast, triggerbot, world
    input/                   controller (XInput/DInput) + raw input sink
    overlay/                 DX11 overlay + ImGui interface
    sdk/                     offsets.hpp + sdk.{h,cpp} + math + readers
  utils/                     gamepath (Epic manifest scan), logging
  vendor/
    config/                  INI save/load
    driver/                  channel abstraction + legacy PEAUTH client
    icons/                   icon manager + textures
    imgui/                   upstream ImGui
    kdmapper/                BYOVD mapper fallback
    camra/                   camra_loader.hpp + embedded driver bytes
updated_offsets/
  Offsets.hpp                dump used by the current build
  HWIDR_fortnite_pack/       latest 44.10 HWIDR pack (Offsets.hpp, Decrypts/, SDK/)
```

---

## Credits

- [Dear ImGui](https://github.com/ocornut/imgui) — overlay UI
- [kdmapper](https://github.com/TheCruZ/kdmapper) — driver mapping
- Intel `iqvw64e.sys` (embedded in the kdmapper fallback)
- HWIDR SDK dump / Fortnite offsets pack

No license is provided; the code is shared as-is for research and educational
use.
