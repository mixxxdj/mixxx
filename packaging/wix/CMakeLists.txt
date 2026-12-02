# Custom action DLL for WiX installer upgrade detection.
# Finds old Muxxx installations with CPACK_WIX_INSTALL_SCOPE "none"
# that the standard FindRelatedProducts action skips due to scope mismatch.
if(WIN32)
  add_library(muxxxupgradecustomaction SHARED muxxxupgradecustomaction.cpp)
  target_link_libraries(muxxxupgradecustomaction PRIVATE msi)
  set_target_properties(
    muxxxupgradecustomaction
    PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/packaging/wix"
      PREFIX ""
      # Use static linking of the CRT,
      # because the MSI-Installer must also work on systems
      # without the Microsoft Visual C++ Redistributable
      MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
  )
endif()
