#!/usr/bin/env bash
# Shared architecture mapping for the AppImage build scripts.
#
# The canonical architecture is the GNU/Linux name used by CMake, the buildenv
# and the AppImage tools: x86_64 or aarch64. Docker is the only place that uses
# a different spelling (amd64/arm64).

appimage_normalize_arch() {
    case "${1:-$(uname -m)}" in
        native) appimage_normalize_arch "$(uname -m)" ;;
        x86_64|amd64) echo x86_64 ;;
        aarch64|arm64) echo aarch64 ;;
        *) return 1 ;;
    esac
}

appimage_docker_platform() {
    case "$1" in
        x86_64) echo linux/amd64 ;;
        aarch64) echo linux/arm64 ;;
        *) return 1 ;;
    esac
}
