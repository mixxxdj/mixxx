# Check the packaged AppImage against the glibc 2.28 floor.  Registered by
# packaging/appimage/appimage.cmake and run by the build script after cpack;
# the script passes the packaged AppImage in APPIMAGE_PATH.  Without an
# AppImage (for example when the tests are run from an IDE before packaging)
# the test reports a skip.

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
message("Checking ${APPIMAGE}")
execute_process(
  COMMAND "${PYTHON_EXECUTABLE}" "${CHECK_SCRIPT}" "${APPIMAGE}"
  RESULT_VARIABLE appimage_check_result
)
if(NOT appimage_check_result EQUAL 0)
  message(
    FATAL_ERROR
    "AppImage floor-deps check failed (${appimage_check_result})"
  )
endif()
