#!/bin/sh

set -eu

find_cmake() {
    if [ -n "${CMAKE_BIN:-}" ]; then
        if [ -x "${CMAKE_BIN}" ]; then
            printf '%s\n' "${CMAKE_BIN}"
            return 0
        fi
        echo "CMAKE_BIN is not executable: ${CMAKE_BIN}" >&2
        return 1
    fi

    if command -v cmake >/dev/null 2>&1; then
        command -v cmake
        return 0
    fi

    for candidate in \
        /opt/homebrew/bin/cmake \
        /usr/local/bin/cmake \
        /opt/local/bin/cmake \
        /Applications/CMake.app/Contents/bin/cmake
    do
        if [ -x "${candidate}" ]; then
            printf '%s\n' "${candidate}"
            return 0
        fi
    done

    echo "CMake was not found. Install CMake or set CMAKE_BIN to its executable path." >&2
    return 1
}

PROJECT_ROOT="$(cd "${SRCROOT}/../.." && pwd)"
GUI_SOURCE_DIR="${PROJECT_ROOT}/desktop/glfw_gui/c"
CMAKE_EXECUTABLE="$(find_cmake)"
GUI_ARCH="${CURRENT_ARCH:-}"
if [ -z "${GUI_ARCH}" ] || [ "${GUI_ARCH}" = "undefined_arch" ]; then
    case "${ARCHS:-}" in
        arm64|arm64e|x86_64|amd64)
            GUI_ARCH="${ARCHS}"
            ;;
        *)
            GUI_ARCH="${NATIVE_ARCH_ACTUAL:-$(uname -m)}"
            ;;
    esac
fi

case "${GUI_ARCH}" in
    arm64|arm64e)
        GUI_ARCH="arm64"
        GUI_LIB_DIR="mac_arm64"
        ;;
    x86_64|amd64)
        GUI_ARCH="x86_64"
        GUI_LIB_DIR="mac_x64"
        ;;
    *)
        echo "Unsupported macOS architecture for glfw_gui: ${GUI_ARCH}" >&2
        exit 1
        ;;
esac

GUI_BUILD_DIR="${DERIVED_FILE_DIR}/glfw_gui-${GUI_ARCH}"
GUI_LIBRARY="${PROJECT_ROOT}/binary/${GUI_LIB_DIR}/libgui.dylib"

"${CMAKE_EXECUTABLE}" -S "${GUI_SOURCE_DIR}" -B "${GUI_BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE="${CONFIGURATION:-Debug}" \
    -DCMAKE_OSX_ARCHITECTURES="${GUI_ARCH}"
"${CMAKE_EXECUTABLE}" --build "${GUI_BUILD_DIR}" --config "${CONFIGURATION:-Debug}" --target gui

if [ ! -f "${GUI_LIBRARY}" ]; then
    echo "glfw_gui build did not produce ${GUI_LIBRARY}" >&2
    exit 1
fi

mkdir -p "${BUILT_PRODUCTS_DIR}"
PRODUCT_DIR="$(cd "${BUILT_PRODUCTS_DIR}" && pwd -P)"
GUI_LIBRARY_DIR="$(cd "$(dirname "${GUI_LIBRARY}")" && pwd -P)"
PRODUCT_LIBRARY="${PRODUCT_DIR}/$(basename "${GUI_LIBRARY}")"
if [ "${GUI_LIBRARY_DIR}/$(basename "${GUI_LIBRARY}")" != "${PRODUCT_LIBRARY}" ]; then
    ditto "${GUI_LIBRARY}" "${PRODUCT_LIBRARY}"
fi
echo "Built ${PRODUCT_LIBRARY}"
