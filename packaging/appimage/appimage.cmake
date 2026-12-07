# AppImage-specific install rules, included from the main CMakeLists.txt
# when MIXXX_APPIMAGE is enabled.

# AppImage desktop file (simplified Exec=mixxx).
# The Exec= key must refer to the binary by basename only, as CPack matches it
# against an installed file.  The Icon= key references the uniquely named
# high-resolution icon installed below, which is also what appimagetool looks
# up at the AppDir root (it uses the desktop file's Icon= name).
set(
  MIXXX_APPIMAGE_DESKTOP_FILE
  "${CMAKE_CURRENT_BINARY_DIR}/mixxx-appimage.desktop"
)
file(
  READ "${CMAKE_CURRENT_SOURCE_DIR}/res/linux/org.mixxx.Mixxx.desktop"
  MIXXX_APPIMAGE_DESKTOP_CONTENT
)
string(
  REGEX REPLACE "\nExec=[^\n]*"
  "\nExec=mixxx"
  MIXXX_APPIMAGE_DESKTOP_CONTENT
  "${MIXXX_APPIMAGE_DESKTOP_CONTENT}"
)
string(
  REGEX REPLACE "\nIcon=[^\n]*"
  "\nIcon=mixxx-512"
  MIXXX_APPIMAGE_DESKTOP_CONTENT
  "${MIXXX_APPIMAGE_DESKTOP_CONTENT}"
)
file(WRITE "${MIXXX_APPIMAGE_DESKTOP_FILE}" "${MIXXX_APPIMAGE_DESKTOP_CONTENT}")

# The 512x512 icon under a unique name, referenced by the AppImage desktop
# file above and by CPACK_PACKAGE_ICON.  The hicolor install provides all
# sizes as mixxx.png for the desktop environments, but a distinct name makes
# the AppImage's top-level icon deterministically the high-resolution one.
install(
  FILES "${CMAKE_CURRENT_SOURCE_DIR}/res/images/icons/512x512/apps/mixxx.png"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/pixmaps"
  RENAME "mixxx-512.png"
)
install(
  FILES "${MIXXX_APPIMAGE_DESKTOP_FILE}"
  # usr/share/applications, not ${CMAKE_INSTALL_DATADIR}/applications: the
  # AppImage AppDir is not a usr-prefixed tree, and appstreamcli's tree
  # validation resolves the appdata's launchable against usr/share/applications.
  DESTINATION "usr/share/applications"
  RENAME "org.mixxx.Mixxx.desktop"
)
# AppStream metadata, so appimagetool's validation and AppStream-aware
# launchers find upstream metadata in the AppImage.  appimagetool derives the
# expected file name from the AppImage desktop file (org.mixxx.Mixxx.desktop ->
# org.mixxx.Mixxx.appdata.xml) and, with appstreamcli installed, validates the
# tree, so the metadata must live under usr/share/metainfo under that name
# with a matching component id and launchable (the reverse-DNS id matches the
# AppDir's desktop file).  It is the unmodified upstream metadata.
install(
  FILES "${CMAKE_CURRENT_SOURCE_DIR}/res/linux/org.mixxx.Mixxx.metainfo.xml"
  DESTINATION "usr/share/metainfo"
  RENAME "org.mixxx.Mixxx.appdata.xml"
)

# Custom AppRun: the CPack AppImage generator uses an AppRun installed in
# the AppDir root if present, falling back to a generated one otherwise.
# The desktop file must use Exec=mixxx (a plain basename), so the
# pasuspender convenience of the original Exec line is reproduced in AppRun
# instead.
install(
  PROGRAMS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/appimage/AppRun"
  DESTINATION .
)

# Install the runtime dependencies of the mixxx binary into AppDir/lib
# (the binary's RUNPATH is $ORIGIN/../lib, set by CPack, so bundled
# libraries must end up in the top-level lib/).
#
# The library set is determined dynamically from the actual dependencies of
# the mixxx binary at install time, so newly introduced dependencies are
# bundled automatically without maintaining a per-library list.  Libraries
# that must be provided by the host system are excluded, based on the
# official AppImage excludelist (see linuxdeploy, which maintains it):
# https://github.com/probonopd/AppImages/blob/master/excludelist
# These are the C library and compiler runtime, GPU driver libraries, the
# core X11 client libraries (which must match the running X server), and
# sound server client libraries (which must match the local server).

# Collect the runtime dependency set from the mixxx binary.  A target's
# dependency set can only be populated by an install(TARGETS) call, so mixxx
# is installed a second time here (to the same destination as the generic
# rule above, which is a harmless idempotent copy).
install(
  TARGETS mixxx
  # The RUNTIME_DEPENDENCY_SET keyword must precede the artifact options
  # (RUNTIME/BUNDLE DESTINATION), or native install() rejects it.
  RUNTIME_DEPENDENCY_SET mixxx_runtime_deps
  RUNTIME DESTINATION "${MIXXX_INSTALL_BINDIR}"
  BUNDLE DESTINATION .
)
install(
  RUNTIME_DEPENDENCY_SET mixxx_runtime_deps
  # The resolution options (DIRECTORIES, PRE_EXCLUDE_REGEXES, ...) must
  # precede the artifact group (LIBRARY DESTINATION), or install() rejects
  # them as unknown arguments.
  DIRECTORIES "${MIXXX_VCPKG_ROOT}/installed/${VCPKG_TARGET_TRIPLET}/lib"
  PRE_EXCLUDE_REGEXES
    # glibc and the compiler runtime
    "^ld-linux.*"
    "^libc\\.so.*"
    "^libm\\.so.*"
    "^libdl\\.so.*"
    "^libpthread\\.so.*"
    "^librt\\.so.*"
    "^libresolv\\.so.*"
    "^libutil\\.so.*"
    "^libnss_.*"
    "^libmvec\\.so.*"
    "^libanl\\.so.*"
    "^libthread_db\\.so.*"
    "^libcidn\\.so.*"
    "^libBrokenLocale\\.so.*"
    "^libstdc\\+\\+\\.so.*"
    "^libgcc_s\\.so.*"
    # GPU / display driver stack
    "^libGL\\.so.*"
    "^libEGL\\.so.*"
    "^libGLX\\.so.*"
    "^libOpenGL\\.so.*"
    "^libGLdispatch\\.so.*"
    "^libdrm\\.so.*"
    "^libglapi\\.so.*"
    "^libgbm\\.so.*"
    # Core X11 client libraries (must match the running X server)
    "^libX11\\.so.*"
    "^libX11-xcb\\.so.*"
    "^libxcb\\.so.*"
    "^libxcb-dri2\\.so.*"
    "^libxcb-dri3\\.so.*"
    "^libwayland-client\\.so.*"
    # Sound server client libraries (must match the local sound server)
    "^libasound\\.so.*"
    # The vcpkg jack2 port is an unversioned weak-API shim (libjack.so) that
    # loads the system JACK at runtime; bundle the shim but keep the real,
    # versioned JACK library delegated so it matches the host's sound server.
    "^libjack\\.so\\.[0-9].*"
    "^libpipewire.*"
    # fontconfig is delegated so it matches the host's font cache and
    # configuration (bundling a different fontconfig version makes it read
    # cache files written by other applications, which can crash).  freetype
    # and harfbuzz are bundled instead: the 2.6 buildenv builds Qt against
    # their current versions, and the glibc-2.28 target systems ship older
    # libraries that do not export the symbols Qt references (e.g.
    # FT_Get_Color_Glyph_Paint), so delegating them would break at runtime.
    "^libfontconfig\\.so.*"
    "^libICE\\.so.*"
    "^libSM\\.so.*"
    "^libuuid\\.so.*"
    "^libz\\.so.*"
    "^libexpat\\.so.*"
    "^libcom_err\\.so.*"
    "^libgpg-error\\.so.*"
    "^libusb-1\\.0\\.so.*"
    "^libgmp\\.so.*"
  LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
)

# Tests against the packaged AppImage.  cpack creates the artifact, so the
# build script runs the normal tests before packaging and these afterwards;
# without an AppImage they report a skip.  They are only registered for
# AppImage builds, so no Python is required for the other platforms.  Python
# is required here because the floor-dependency check must not disappear
# silently.
# The artifact checks are part of the AppImage build, so enable CTest here as
# well: CMakeLists.txt only calls enable_testing() for the unit tests.
enable_testing()
find_package(Python3 3.7 COMPONENTS Interpreter REQUIRED)
add_test(
  NAME appimage_smoke
  COMMAND
    ${CMAKE_COMMAND} "-DAPPIMAGE_BINARY_DIR=${CMAKE_BINARY_DIR}" -P
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/appimage/smoke_test.cmake"
)
add_test(
  NAME appimage_floor_deps
  COMMAND
    ${CMAKE_COMMAND} "-DAPPIMAGE_BINARY_DIR=${CMAKE_BINARY_DIR}"
    "-DPYTHON_EXECUTABLE=${Python3_EXECUTABLE}"
    "-DCHECK_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tools/check_appimage_floor_deps.py"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/packaging/appimage/floor_deps_test.cmake"
)
set_tests_properties(
  appimage_smoke
  appimage_floor_deps
  PROPERTIES
    LABELS appimage
    SKIP_REGULAR_EXPRESSION "No AppImage found"
    TIMEOUT 120
)
# The smoke test passes when Mixxx starts and fails on loader errors.  A
# non-zero exit from --version is fine, the output decides.
set_tests_properties(
  appimage_smoke
  PROPERTIES
    PASS_REGULAR_EXPRESSION
      "Mixxx [0-9]|Using preferences|Selected Qt style|ConfigObject:"
    FAIL_REGULAR_EXPRESSION
      "Inconsistency detected by ld.so|error while loading shared libraries|cannot open shared object file"
)
