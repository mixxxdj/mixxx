# Run the packaged AppImage once so ctest can check its output against the
# regular expressions set in packaging/appimage/appimage.cmake.  Registered
# there and run by the build script after cpack; the script passes the
# packaged AppImage in APPIMAGE_PATH.  Without an AppImage (for example when
# the tests are run from an IDE before packaging) the test reports a skip.

if(DEFINED ENV{APPIMAGE_PATH})
  set(APPIMAGE "$ENV{APPIMAGE_PATH}")
  if(NOT APPIMAGE OR NOT EXISTS "${APPIMAGE}")
    message(FATAL_ERROR "Requested AppImage does not exist: ${APPIMAGE}")
  endif()
else()
  file(GLOB appimages "${APPIMAGE_BINARY_DIR}/*.AppImage")
  foreach(candidate IN LISTS appimages)
    if(NOT APPIMAGE OR "${candidate}" IS_NEWER_THAN "${APPIMAGE}")
      set(APPIMAGE "${candidate}")
    endif()
  endforeach()
endif()
if(NOT APPIMAGE OR NOT EXISTS "${APPIMAGE}")
  message("No AppImage found in ${APPIMAGE_BINARY_DIR}, skipping")
  return()
endif()
message("Running ${APPIMAGE} --version")
execute_process(
  COMMAND
    ${CMAKE_COMMAND} -E env APPIMAGE_EXTRACT_AND_RUN=1 "${APPIMAGE}" --version
  OUTPUT_VARIABLE appimage_output
  ERROR_VARIABLE appimage_error
  TIMEOUT 60
)
message("${appimage_output}${appimage_error}")
