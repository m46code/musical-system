; SpectralSuite Portable Extractor / Installer (NSIS)
; Parameterized for both Windows 64-bit (/DARCH=x64) and 32-bit (/DARCH=x86).
; Strictly portable: ZERO registry writes, ZERO %AppData%, ZERO %LocalAppData%,
; ZERO Start Menu shortcuts, ZERO Windows Uninstall entries.

Unicode true
SetCompressor /SOLID lzma

!ifndef ARCH
  !define ARCH "x64"
!endif

!ifndef PAYLOAD_DIR
  !define PAYLOAD_DIR "payload"
!endif

!define APP_NAME "SpectralSuite Portable (SpectralQ4 + PitchCraft) [${ARCH}]"
!define OUT_FILE "SpectralSuite_Portable_Setup_win_${ARCH}.exe"

Name "${APP_NAME}"
OutFile "${OUT_FILE}"
RequestExecutionLevel user
ShowInstDetails show
AutoCloseWindow false
BrandingText "100% Portable (${ARCH}) — No Registry / No AppData"

; Default target is a local subfolder next to the .exe (works on USB drives too)
InstallDir "$EXEDIR\SpectralSuite_Portable_win_${ARCH}"

!include "MUI2.nsh"
!define MUI_ABORTWARNING
!define MUI_DIRECTORYPAGE_TEXT_TOP "Выберите любую папку для распаковки SpectralQ4.vst3 и PitchCraft.vst3 (${ARCH}). Подходит папка VST3 или USB-флешка. В реестр, %AppData% и меню «Пуск» ничего не записывается."

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_LANGUAGE "Russian"
!insertmacro MUI_LANGUAGE "English"

Section "SpectralQ4 & PitchCraft VST3 (Portable ${ARCH})" SecMain
    SetOutPath "$INSTDIR"

    ; Extract both standalone VST3 bundles
    SetOutPath "$INSTDIR\SpectralQ4.vst3"
    File /r "${PAYLOAD_DIR}\SpectralQ4.vst3\*.*"

    SetOutPath "$INSTDIR\PitchCraft.vst3"
    File /r "${PAYLOAD_DIR}\PitchCraft.vst3\*.*"

    ; Create local portable data directories right beside each plugin binary
    CreateDirectory "$INSTDIR\SpectralQ4_Data"
    CreateDirectory "$INSTDIR\SpectralQ4_Data\Presets"
    CreateDirectory "$INSTDIR\SpectralQ4_Data\Cache"

    CreateDirectory "$INSTDIR\PitchCraft_Data"
    CreateDirectory "$INSTDIR\PitchCraft_Data\Presets"
    CreateDirectory "$INSTDIR\PitchCraft_Data\Cache"

    ; Optional marker readme inside destination folder
    SetOutPath "$INSTDIR"
    File "${PAYLOAD_DIR}\PORTABLE_INFO_RU.txt"
SectionEnd
