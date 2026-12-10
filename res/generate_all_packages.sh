#!/bin/bash
#
# This file is part of the alsa-rme-adi2-volume-control project
#
# Create the tar.bz2 files of all the released versions of the project,
# for all the supported architectures, by running
# the generate_package.sh script on each compiled executable.
#
# This script requires a directory named aravc_binaries
# to exist next to the repository root directory alsa-rme-adi2-volume-control,
# with the following structure:
#
# aravc_binaries/$VERSION/$ARCHITECTURE/alsa-rme-adi2-volume-control
#
# where VERSION can be X.Y.Z or "latest" or "devel", and
# ARCHITECTURE is one of the supported architectures.
#
# To print the usage message, run: bash generate_all_packages.sh --help
#
set -euo pipefail

# Name of the service
SERVICE_NAME="alsa-rme-adi2-volume-control"

# Versions and architectures which the packages are created for
VERSIONS=("1.0.0" "1.0.1" "1.0.2" "1.1.0" "1.2.0" "2.0.0" "3.0.0" "4.0.0" "latest" "devel")
ARCHITECTURES=("aarch64" "arm" "x86_64" "volumio_amd64" "volumio_armhf")

# ###########################################################################
# DO NOT MODIFY BELOW THIS LINE!
# ###########################################################################

# Script and project directory absolute paths
SCRIPT_DIRECTORY_PATH="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIRECTORY_PATH="$(cd "$SCRIPT_DIRECTORY_PATH/.." && pwd)"

# File names
EXECUTABLE_FILE_NAME="$SERVICE_NAME"

# Absolute source paths
# (they depend on the structure of the source repository)
GENERATE_PACKAGE_SCRIPT_FILE_PATH="$SCRIPT_DIRECTORY_PATH/generate_package.sh"

# Script CLI defaults
EXECUTABLES_ROOT_DIRECTORY_PATH="$PROJECT_DIRECTORY_PATH/../aravc_binaries"
OUTPUT_DIRECTORY_PATH="$PROJECT_DIRECTORY_PATH/pkgs"

# Keep track of the outcome for each version and architecture
CREATED_COUNT=0
FAILED_COUNT=0
SKIPPED_COUNT=0

# Parse arguments
while [[ $# -gt 0 ]]; do
    case "$1" in
        --executables-directory|--output-directory)
            if [[ $# -lt 2 ]]; then
                echo "[ERRO] Option $1 requires a value."
                exit 1
            fi
            ;;&
        --executables-directory)
            EXECUTABLES_ROOT_DIRECTORY_PATH="$2"
            shift 2
            ;;
        --output-directory)
            OUTPUT_DIRECTORY_PATH="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: bash $0 [options]"
            echo ""
            echo "Options:"
            echo "  --executables-directory PATH    Path to the directory containing the compiled executables (default: 'aravc_binaries/' next to the project directory)"
            echo "  --output-directory PATH         Path to the directory where the packages are written (default: 'pkgs/')"
            echo "  -h, --help                      Print this message and exit"
            echo ""
            echo "The compiled executables must be located at: PATH/VERSION/ARCHITECTURE/$EXECUTABLE_FILE_NAME"
            echo ""
            echo "Versions:      ${VERSIONS[*]}"
            echo "Architectures: ${ARCHITECTURES[*]}"
            exit 0
            ;;
        *)
            echo "[ERRO] Unknown option: $1"
            exit 1
            ;;
    esac
done

echo "[INFO] Executables directory: '$EXECUTABLES_ROOT_DIRECTORY_PATH'"
echo "[INFO] Output directory:      '$OUTPUT_DIRECTORY_PATH'"
echo "[INFO] Versions:              '${VERSIONS[*]}'"
echo "[INFO] Architectures:         '${ARCHITECTURES[*]}'"

# Check the inputs
if [[ ! -f $GENERATE_PACKAGE_SCRIPT_FILE_PATH ]]; then
    echo "[ERRO] File '$GENERATE_PACKAGE_SCRIPT_FILE_PATH' does not exist."
    exit 3
fi
if [[ ! -d $EXECUTABLES_ROOT_DIRECTORY_PATH ]]; then
    echo "[ERRO] Directory '$EXECUTABLES_ROOT_DIRECTORY_PATH' does not exist."
    echo "[ERRO] Please create it, with structure 'VERSION/ARCHITECTURE/$EXECUTABLE_FILE_NAME', or specify its path with --executables-directory."
    exit 3
fi
if [[ ! -d $OUTPUT_DIRECTORY_PATH ]]; then
    echo "[ERRO] Directory '$OUTPUT_DIRECTORY_PATH' does not exist."
    exit 3
fi

# Create a package for each version and architecture
for VERSION in "${VERSIONS[@]}"; do
    for ARCHITECTURE in "${ARCHITECTURES[@]}"; do
        EXECUTABLE_FILE_PATH="$EXECUTABLES_ROOT_DIRECTORY_PATH/$VERSION/$ARCHITECTURE/$EXECUTABLE_FILE_NAME"

        if [[ ! -f $EXECUTABLE_FILE_PATH ]]; then
            echo "[WARN] Unable to find the executable '$EXECUTABLE_FILE_PATH', skipping it"
            SKIPPED_COUNT=$((SKIPPED_COUNT + 1))
            continue
        fi

        # the output of the generate_package.sh script is shown only if it fails
        GENERATE_PACKAGE_RETURN_CODE=0
        GENERATE_PACKAGE_OUTPUT="$(
            bash "$GENERATE_PACKAGE_SCRIPT_FILE_PATH" \
                --architecture "$ARCHITECTURE" \
                --version "$VERSION" \
                --executable "$EXECUTABLE_FILE_PATH" \
                --output-directory "$OUTPUT_DIRECTORY_PATH" 2>&1
        )" || GENERATE_PACKAGE_RETURN_CODE=$?

        if [[ $GENERATE_PACKAGE_RETURN_CODE -ne 0 ]]; then
            echo "[ERRO] Unable to create the package for version '$VERSION' and architecture '$ARCHITECTURE' (return code '$GENERATE_PACKAGE_RETURN_CODE'):"
            echo "$GENERATE_PACKAGE_OUTPUT"
            FAILED_COUNT=$((FAILED_COUNT + 1))
            continue
        fi

        echo "[INFO] Created package for version '$VERSION' and architecture '$ARCHITECTURE'"
        CREATED_COUNT=$((CREATED_COUNT + 1))
    done
done

echo "[INFO] Packages created: '$CREATED_COUNT', skipped: '$SKIPPED_COUNT', failed: '$FAILED_COUNT'"

if [[ $FAILED_COUNT -ne 0 ]]; then
    exit 3
fi
exit 0
