# Rockbox for Symbian S60 (Nokia 6790 Surge)

Port by Kevin LeBlanc (eggplant48). Rockbox runs as a normal S60 application
next to the phone OS, the way the Android and 3DS ports do. It does not
replace the firmware.

**Status: builds completely, not yet run on a phone.**

* With the real S60 3rd Edition FP2 SDK and Open C 1.7, everything builds:
  the Rockbox core, all 40 codecs, all 164 plugins, `rockbox.exe` and a
  self-signed `.sis`.
* The codec/plugin loader loads and relocates every one of those codecs
  and plugins (tested on the PC).
* Nothing has run on the Surge yet.

## How it works

```
 UI thread (Symbian)            rockbox (pthread)              rb-irq (pthread)
 ───────────────────            ─────────────────              ───────────────
 CAknAppUi + window      ◄───   Rockbox main() and every       tick + user timer
 keys → s60_key_event()  lcd    Rockbox thread, switched by    = emulated timer IRQ
 RemCon → media keys     present the ARM asm scheduler
 backlight keep-alive           Open C for files                rb-audio (RThread)
                                                                ──────────────────
                                                                CMdaAudioOutputStream
                                                                = emulated PCM DMA IRQ
```

* **Interrupts** are emulated the way the 3DS port does it
  (`firmware/target/hosted/symbian/kernel-s60.c`). One recursive mutex is
  held by the Rockbox thread while "IRQs are disabled". The tick thread and
  the audio thread take that mutex around every handler.
* **Threads**: Rockbox uses its own ARM context switch
  (`asm/arm/thread-classic.c`, `ASSEMBLER_THREADS`) inside one OS thread,
  so there is no pthread per Rockbox thread.
* **LCD**: Rockbox draws into its normal RGB565 framebuffer.
  `lcd_update_rect()` copies the dirty area into a shadow buffer. The UI
  thread then blits that buffer to a `CFbsBitmap` and onto the window.
* **Audio**: one 44.1 kHz 16-bit stereo `CMdaAudioOutputStream` with 3 ×
  16 kB buffers on its own thread. Rockbox resamples everything else.
* **Files**: Open C POSIX calls. `PIVOT_ROOT "E:"` makes `/.rockbox` mean
  `E:/.rockbox` on the memory card.
* **Codecs and plugins**: built as ARM ELF shared objects. `lc-s60.c`
  loads them into `RChunk::CreateLocalCode()` memory, applies the
  relocations and flushes the caches with `User::IMB_Range`. Symbian's own
  DLLs can't be used for this: they export by ordinal and have to be
  installed and signed.
* **Build split**: Rockbox's make and a modern `arm-none-eabi-gcc` build
  the core into one static library, `librockbox-s60.a`. The S60 SDK
  (GCCE + elf2e32) then links it into `rockbox.exe` together with the
  C++ shell in `src/`.

## Keys (Surge)

| Key | Rockbox |
|---|---|
| D-pad | up / down / left / right |
| D-pad centre | select (play/pause in the WPS) |
| Left softkey | menu (hold: quick screen) |
| Right softkey | back |
| Green call key | hotkey (hold in browser: WPS) |
| C (backspace) | power (hold: stop, hold long: quit) |
| Space | play/pause in the WPS, or go to the WPS from the browser |
| `,` / `.` | previous / next track (hold: seek) |
| Side volume keys, headset buttons | volume, play/pause, next/prev |

Plugins use the PSP key maps, because the button names are the same.

## Building on Fedora

You need:
* `gnupoc-package-1.21.tar.gz` (github.com/mstorsjo/gnupoc-package)
* `S60_3rd_Edition_SDK_Feature_Pack_2_v1_1_en.zip`
* `s60_open_c_cpp_plug_in_v1_7_en.zip`
* `sudo dnf install arm-none-eabi-gcc-cs arm-none-eabi-gcc-cs-c++
  arm-none-eabi-binutils-cs arm-none-eabi-newlib unshield openssl-devel
  zlib-devel perl python3 patch`

CodeSourcery's GCCE isn't needed. `s60-gcce-kit/setup.sh` sets up the SDK
with stand-ins for it that wrap the modern arm-none-eabi toolchain:
* compiler wrappers with GCCE's Symbian ABI settings
* the Symbian linker layout (`lib/symbian.ld`)
* the SDK's import libraries, rebuilt so binutils 2.4x accepts them
  (same symbols and ordinals, checked one by one)
* GnuPoc's tools patched for current compilers and OpenSSL 3, including
  two fixes to elf2e32 for what GNU ld emits

```sh
./s60-gcce-kit/setup.sh gnupoc-package-1.21.tar.gz \
    S60_3rd_Edition_SDK_Feature_Pack_2_v1_1_en.zip \
    s60_open_c_cpp_plug_in_v1_7_en.zip ~/symbian

export EPOCROOT=~/symbian/s60_32/
export PATH=~/symbian/csl-gcc/bin:${EPOCROOT}epoc32/tools:$PATH

mkdir build-surge && cd build-surge
../tools/configure --target=nokia6790 --type=n
make -j$(nproc)          # core library, codecs, plugins
make zip                 # rockbox.zip with the .rockbox folder
make s60                 # links rockbox.exe with abld
make s60sis              # rockbox-s60-signed.sis (self-signed)
```

## Installing on the phone

1. Go to *Application manager → Settings* and set *Software installation*
   to *All*, so self-signed packages install.
2. Install `pips_s60_1_7_ss.sis` (the Open C runtime, from
   `$EPOCROOT/nokia_plugin/openc/s60opencsis/`), then
   `rockbox-s60-signed.sis`.
3. Unzip `rockbox.zip` to the root of the memory card, so you have
   `E:\.rockbox\`.

The certificate is valid from 2008 to 2037, so a phone whose clock has
reset can still install the package.

## Things to watch on first boot

* **C++ exceptions (leaves).** `User::Leave` and `TRAP` go through
  Symbian's own runtime (`drtaeabi`), with GCC's personality routine
  linked in, the same arrangement real GCCE uses. If the app dies on the
  first leave, look here first.
* **libgcc warnings.** ld warns that libgcc "uses variable-size enums"
  and "4-byte wchar_t". That's harmless: no libgcc function passes enums
  or wchar_t.
* **Softkeys.** With the softkey bar hidden, the left and right softkeys
  should arrive as `EStdKeyDevice0` and `EStdKeyDevice1`. If they don't,
  log `iScanCode` in `CRockboxContainer::OfferKeyEventL`.
* **Static data.** Rockbox's 7 MB audio buffer is static data in the exe.
  If the exe won't start, lower `memory=` in the configure entry.
* **Debug output.** `--type=d` builds send `DEBUGF` to RDebug. Define
  `S60_DEBUG_TO_FILE` to also write `E:\.rockbox\s60debug.txt`.

## TODO

* Battery level (`CTelephony::GetBatteryInfo`) and charger state
* App icon (SVG → `.mif` with mifconv)
* Send RemCon responses (`VolumeUpResponse()` etc.)
* Free space on the card (`RFs::Volume`) for `volume_size()`
* Headphone detection, and pausing during a phone call (the stream gets
  preempted; check `MaoscPlayComplete`'s error code)
* Exiting while Rockbox is still starting up

## Other phones

Put the shared code behind `NOKIA_S60` (already done). Each phone then
needs its own config header and configure entry:

| Phone | Platform | Screen | Notes |
|---|---|---|---|
| E71 | S60 3rd FP1 | 320×240 | same as the Surge, different config name |
| N95 | S60 3rd FP1 | 240×320 portrait | portrait LCD size; media keys come via RemCon |
| 5800 XpressMusic | S60 5th | 640×360 | add `HAVE_TOUCHSCREEN`, feed `TPointerEvent`s from `HandlePointerEventL` and enable `keymap-touchscreen.c` |

Change `S60_LCD_WIDTH`/`S60_LCD_HEIGHT` in `src/s60config.h` to match,
and `EAppOrientationLandscape` in `s60app.cpp` for portrait phones.
