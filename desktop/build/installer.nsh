; (0.0.59) like Steam: Premium Games itself lives in C:\Program Files\PREMIUM GAMES\APP, next to Games, Engine, Saves...
; (once Windows let the PC's users write in C:\Program Files\Premium Games). Otherwise the usual place.
!macro preInit
!ifndef BUILD_UNINSTALLER   ; electron-builder runs the installer once to make the uninstaller: nothing then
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
