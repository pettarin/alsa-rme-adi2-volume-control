#!/bin/bash
#
# This file is part of the alsa-rme-adi2-volume-control project
#
# Create a tar.bz2 file containing a release of the project,
# structured as the res/package_template/ directory.
#
# The executable must have been compiled already:
# this script does not compile it.
#
# To print the usage message, run: bash package.sh --help
#
set -euo pipefail

# Name of the service
SERVICE_NAME="alsa-rme-adi2-volume-control"

# Script and project directory absolute paths
SCRIPT_DIRECTORY_PATH="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIRECTORY_PATH="$(cd "$SCRIPT_DIRECTORY_PATH/.." && pwd)"

# Absolute source paths
# (they depend on the structure of the source repository)
PACKAGE_TEMPLATE_DIRECTORY_PATH="$SCRIPT_DIRECTORY_PATH/package_template"
VERSION_SOURCE_FILE_PATH="$PROJECT_DIRECTORY_PATH/VERSION"

# Script CLI defaults
ARCHITECTURE="$(arch)"
EXECUTABLE_FILE_PATH="$PROJECT_DIRECTORY_PATH/src/alsa/bin/$SERVICE_NAME"
OUTPUT_DIRECTORY_PATH="$PROJECT_DIRECTORY_PATH/pkgs"
VERSION=""

# Parse arguments
while [[ $# -gt 0 ]]; do
    case "$1" in
        --architecture|--executable|--output-directory|--version)
            if [[ $# -lt 2 ]]; then
                echo "[ERRO] Option $1 requires a value."
                exit 1
            fi
            ;;&
        --architecture)
            ARCHITECTURE="$2"
            shift 2
            ;;
        --executable)
            EXECUTABLE_FILE_PATH="$2"
            shift 2
            ;;
        --output-directory)
            OUTPUT_DIRECTORY_PATH="$2"
            shift 2
            ;;
        --version)
            VERSION="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: bash $0 [options]"
            echo ""
            echo "Options:"
            echo "  --architecture STRING       Architecture of the executable (default: the one detected by command 'arch')"
            echo "  --executable PATH           Path to the compiled executable (default: 'src/alsa/bin/$SERVICE_NAME' in the project directory)"
            echo "  --output-directory PATH     Path to the directory where the package is written (default: 'pkgs/')"
            echo "  --version STRING            Version of the package (default: the contents of the 'VERSION' file in the project directory)"
            echo ""
            echo "The package is written to: PATH/$SERVICE_NAME-VERSION-ARCHITECTURE.tar.bz2"
            echo ""
            echo "Note: the executable must have been compiled already, this script does not compile it"
            exit 0
            ;;
        *)
            echo "[ERRO] Unknown option: $1"
            exit 1
            ;;
    esac
done

# Default version: the one of the source repository
if [[ $VERSION == "" ]]; then
    if [[ ! -f $VERSION_SOURCE_FILE_PATH ]]; then
        echo "[ERRO] File '$VERSION_SOURCE_FILE_PATH' does not exist."
        echo "[ERRO] Please specify the version with --version."
        exit 3
    fi
    VERSION="$(head -n 1 "$VERSION_SOURCE_FILE_PATH")"
fi

# Use the same architecture names as the install script
#
# - amd64, x86_64              -> x86_64
# - arm, armhf, armv7l, armv8l -> arm
# - aarch64, arm64             -> aarch64
if [[ $ARCHITECTURE == "amd64" ]] || [[ $ARCHITECTURE == "x86_64" ]]; then
    ARCHITECTURE="x86_64"
elif [[ $ARCHITECTURE == "arm" ]] || [[ $ARCHITECTURE == "armhf" ]] || [[ $ARCHITECTURE == "armv7l" ]] || [[ $ARCHITECTURE == "armv8l" ]]; then
    ARCHITECTURE="arm"
elif [[ $ARCHITECTURE == "aarch64" ]] || [[ $ARCHITECTURE == "arm64" ]]; then
    ARCHITECTURE="aarch64"
fi

# The version and the architecture are used in file names
for VALUE in "$VERSION" "$ARCHITECTURE"; do
    if [[ ! $VALUE =~ ^[A-Za-z0-9._+-]+$ ]]; then
        echo "[ERRO] Value '$VALUE' is not a valid version or architecture."
        echo "[ERRO] Only letters, digits, and the characters '.', '_', '+', '-' are allowed."
        exit 1
    fi
done

PACKAGE_NAME="$SERVICE_NAME-$VERSION-$ARCHITECTURE"
PACKAGE_FILE_PATH="$OUTPUT_DIRECTORY_PATH/$PACKAGE_NAME.tar.bz2"

echo "[INFO] Version:          '$VERSION'"
echo "[INFO] Architecture:     '$ARCHITECTURE'"
echo "[INFO] Executable:       '$EXECUTABLE_FILE_PATH'"
echo "[INFO] Output directory: '$OUTPUT_DIRECTORY_PATH'"

# Check the inputs
if [[ ! -d $PACKAGE_TEMPLATE_DIRECTORY_PATH ]]; then
    echo "[ERRO] Directory '$PACKAGE_TEMPLATE_DIRECTORY_PATH' does not exist."
    exit 3
fi
if [[ ! -f $EXECUTABLE_FILE_PATH ]]; then
    echo "[ERRO] File '$EXECUTABLE_FILE_PATH' does not exist."
    echo "[ERRO] Please compile the executable first, or specify its path with --executable."
    exit 3
fi
# an executable is an ELF file, which starts with the bytes 0x7F 'E' 'L' 'F'
if [[ "$(head -c 4 "$EXECUTABLE_FILE_PATH" | od -A n -t x1 | tr -d ' \n')" != "7f454c46" ]]; then
    echo "[ERRO] File '$EXECUTABLE_FILE_PATH' is not an executable."
    exit 3
fi
if [[ ! -d $OUTPUT_DIRECTORY_PATH ]]; then
    echo "[ERRO] Directory '$OUTPUT_DIRECTORY_PATH' does not exist."
    exit 3
fi
for COMMAND in tar bzip2; do
    if ! command -v "$COMMAND" &>/dev/null; then
        echo "[ERRO] Unable to find $COMMAND to create the package."
        exit 3
    fi
done

# Assemble the package in a temporary directory, removed on exit
STAGING_DIRECTORY_PATH="$(mktemp -d)"
trap 'rm -rf "$STAGING_DIRECTORY_PATH"' EXIT
# the directory inside the package is named after the service only:
# the version and the architecture are in the name of the package file,
# and in the VERSION and ARCHITECTURE files inside the package
PACKAGE_DIRECTORY_PATH="$STAGING_DIRECTORY_PATH/$SERVICE_NAME"

echo "[INFO] Assembling package ..."

# copy the template, replacing the symbolic links
# with the files and directories they point to
cp -R -L "$PACKAGE_TEMPLATE_DIRECTORY_PATH" "$PACKAGE_DIRECTORY_PATH"

# remove the placeholders keeping the empty directories of the template
find "$PACKAGE_DIRECTORY_PATH" -type f -name ".keep" -delete

# the version of the package might differ from the one of the source repository
echo "$VERSION" > "$PACKAGE_DIRECTORY_PATH/VERSION"

# the architecture of the executable contained in the package
echo "$ARCHITECTURE" > "$PACKAGE_DIRECTORY_PATH/ARCHITECTURE"

# add the executable
mkdir -p "$PACKAGE_DIRECTORY_PATH/bin"
cp "$EXECUTABLE_FILE_PATH" "$PACKAGE_DIRECTORY_PATH/bin/$SERVICE_NAME"

# normalize the permissions
find "$PACKAGE_DIRECTORY_PATH" -type d -exec chmod 755 {} +
find "$PACKAGE_DIRECTORY_PATH" -type f -exec chmod 644 {} +
chmod 755 "$PACKAGE_DIRECTORY_PATH/bin/$SERVICE_NAME"

echo "[INFO] Assembling package ... done"

echo "[INFO] Creating package file ..."
tar -c -j \
    --owner=0 --group=0 --numeric-owner \
    -f "$PACKAGE_FILE_PATH" \
    -C "$STAGING_DIRECTORY_PATH" \
    "$SERVICE_NAME"
echo "[INFO] Creating package file ... done"

echo "[INFO] Package file: '$PACKAGE_FILE_PATH'"
exit 0
