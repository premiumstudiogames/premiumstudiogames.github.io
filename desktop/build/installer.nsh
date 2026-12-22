; (0.0.59) like Steam: Premium Games itself lives in C:\Program Files\PREMIUM GAMES\APP, next to Games, Engine, Saves...
; (once Windows let the PC's users write in C:\Program Files\Premium Games). Otherwise the usual place.
!macro preInit
!ifndef BUILD_UNINSTALLER   ; electron-builder runs the installer once to make the uninstaller: nothing then
  ; (0.0.65) an install / update is running: Premium Games' keeper must not start the old copy meanwhile (it waits for the new one)
  CreateDirectory "$APPDATA\Premium Studio"
  ClearErrors
  FileOpen $1 "$APPDATA\Premium Studio\updating.flag" w
  IfErrors +3
  FileWrite $1 "installer"
  FileClose $1
  ClearErrors
  CreateDirectory "$PROGRAMFILES64\PREMIUM GAMES\APP"
  ClearErrors
  FileOpen $0 "$PROGRAMFILES64\PREMIUM GAMES\APP\.pg-w" w
  IfErrors pgPfNo
  FileClose $0
  Delete "$PROGRAMFILES64\PREMIUM GAMES\APP\.pg-w"
  WriteRegExpandStr HKCU "${INSTALL_REGISTRY_KEY}" InstallLocation "$PROGRAMFILES64\PREMIUM GAMES\APP"
  pgPfNo:
  ClearErrors
!endif
!macroend
; (0.0.64) the app's folder in capitals: Premium Games is closed while it installs, so «App» can become «APP» here (no prompt needed:
; the PC's users may change things inside C:\Program Files\PREMIUM GAMES)
!macro customInstall
  IfFileExists "$PROGRAMFILES64\PREMIUM GAMES\APP\*.*" 0 pgCaseEnd
  StrCmp $INSTDIR "$PROGRAMFILES64\PREMIUM GAMES\APP" 0 pgCaseEnd
  SetOutPath "$TEMP"
  ClearErrors
  Rename "$PROGRAMFILES64\PREMIUM GAMES\APP" "$PROGRAMFILES64\PREMIUM GAMES\APP.~case"
  IfErrors pgCaseEnd
  Rename "$PROGRAMFILES64\PREMIUM GAMES\APP.~case" "$PROGRAMFILES64\PREMIUM GAMES\APP"
  IfErrors 0 pgCaseEnd
  Rename "$PROGRAMFILES64\PREMIUM GAMES\APP.~case" "$INSTDIR"
  pgCaseEnd:
  ClearErrors
!macroend
