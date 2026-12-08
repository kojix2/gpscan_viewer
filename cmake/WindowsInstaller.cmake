if(NOT CPACK_GENERATOR STREQUAL "NSIS")
  return()
endif()

set(_gpscan_progid "GPScanViewer.gpscan")
string(REPLACE "/" "\\" _gpscan_bindir "${CPACK_NSIS_EXECUTABLES_DIRECTORY}")

# Register an Open With candidate without setting the extension's default.
string(CONFIGURE [=[
  WriteRegStr SHCTX "Software\Classes\@_gpscan_progid@" "" "GPScan Viewer"
  WriteRegStr SHCTX "Software\Classes\@_gpscan_progid@\DefaultIcon" "" "$\"$INSTDIR\@_gpscan_bindir@\gpscan_viewer.exe$\",0"
  WriteRegStr SHCTX "Software\Classes\@_gpscan_progid@\shell\open\command" "" "$\"$INSTDIR\@_gpscan_bindir@\gpscan_viewer.exe$\" $\"%1$\""
  WriteRegStr SHCTX "Software\Classes\.gpscan\OpenWithProgids" "@_gpscan_progid@" ""
  System::Call "shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)"
]=] CPACK_NSIS_EXTRA_INSTALL_COMMANDS @ONLY)

string(CONFIGURE [=[
  DeleteRegValue SHCTX "Software\Classes\.gpscan\OpenWithProgids" "@_gpscan_progid@"
  DeleteRegKey SHCTX "Software\Classes\@_gpscan_progid@"
  System::Call "shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)"
]=] CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS @ONLY)
