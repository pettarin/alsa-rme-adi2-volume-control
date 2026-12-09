#!/bin/bash
#
# This file is part of the alsa-rme-adi2-volume-control project
#
# To print the usage message, run: bash install.sh --help
#
set -euo pipefail

# Name of the service
SERVICE_NAME="alsa-rme-adi2-volume-control"

# Remote repository which the released packages are downloaded from
REMOTE_REPOSITORY_URL_PREFIX="https://github.com/pettarin/$SERVICE_NAME"

# Alternate remote repository, holding all the released packages
# in a single directory, used if the --use-alternate-repository
# option is specified,
# or if the "devel" version is requested with --version devel
ALTERNATE_REMOTE_REPOSITORY_URL_PREFIX="https://www.albertopettarin.it/$SERVICE_NAME"

# ###########################################################################
# DO NOT MODIFY BELOW THIS LINE!
# ###########################################################################

# Architecture of the current machine,
# used to determine the released package to download
#
# Supported values:
# - amd64, x86_64              -> x86_64
# - arm, armhf, armv7l, armv8l -> arm
# - aarch64, arm64             -> aarch64
# - volumio_amd64              -> volumio_amd64
# - volumio_armhf              -> volumio_armhf
ARCHITECTURE="$(arch)"

# Script and project directory absolute paths
SCRIPT_DIRECTORY_PATH="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIRECTORY_PATH="$SCRIPT_DIRECTORY_PATH"

# File names
SERVICE_SYSTEMD_UNIT_FILE_NAME="$SERVICE_NAME.service"
SERVICE_EXECUTABLE_FILE_NAME="$SERVICE_NAME"
SERVICE_UDEV_RULES_FILE_NAME="99-$SERVICE_NAME.rules"

# Absolute source paths
# (they depend on the structure of the source repository)
VERSION_SOURCE_FILE_PATH="$PROJECT_DIRECTORY_PATH/VERSION"
SERVICE_EXECUTABLE_SOURCE_FILE_PATH="$PROJECT_DIRECTORY_PATH/src/alsa/bin/$SERVICE_EXECUTABLE_FILE_NAME"

# Absolute destination paths
# (they do NOT depend on the structure of the source repository)
SERVICE_EXECUTABLE_DESTINATION_FILE_PATH="/usr/local/bin/$SERVICE_EXECUTABLE_FILE_NAME"
SERVICE_SYSTEMD_UNIT_DESTINATION_FILE_PATH="/lib/systemd/system/$SERVICE_SYSTEMD_UNIT_FILE_NAME"
SERVICE_UDEV_RULES_DESTINATION_FILE_PATH="/etc/udev/rules.d/$SERVICE_UDEV_RULES_FILE_NAME"

# Keep track if a downloader is present
DOWNLOADER=""
DOWNLOADER_COMMAND_LINE=""

# Keep track if a package manager is present
PACKAGE_MANAGER=""
PACKAGE_MANAGER_COMMAND_LINE=""
PACKAGE_MANAGER_BUILD_DEPENDENCIES=""
PACKAGE_MANAGER_RUN_DEPENDENCIES=""

# Script CLI defaults
COMPILE=0
FROM_SOURCE=0
INSTALL_BUILD_DEPENDENCIES=0
INSTALL_RUN_DEPENDENCIES=1
INSTALL_SYSTEMD=1
INSTALL_UDEV=1
RUN_ARGUMENTS=""
UNINSTALL=1
UNINSTALL_ONLY=0
USE_ALTERNATE_REPOSITORY=0
VERSION="latest"

# Parse arguments
while [[ $# -gt 0 ]]; do
    case "$1" in
        --architecture)
            ARCHITECTURE="$2"
            shift 2
            ;;
        --from-source)
            FROM_SOURCE=1
            COMPILE=1
            shift
            ;;
        --install-build-dependencies)
            INSTALL_BUILD_DEPENDENCIES=1
            shift
            ;;
        --no-compile)
            COMPILE=0
            shift
            ;;
        --no-install-run-dependencies)
            INSTALL_RUN_DEPENDENCIES=0
            shift
            ;;
        --no-install-systemd)
            INSTALL_SYSTEMD=0
            shift
            ;;
        --no-install-udev)
            INSTALL_UDEV=0
            shift
            ;;
        --no-uninstall-first)
            UNINSTALL=0
            shift
            ;;
        --run-arguments)
            RUN_ARGUMENTS="$2"
            shift 2
            ;;
        --uninstall)
            UNINSTALL=1
            UNINSTALL_ONLY=1
            shift
            ;;
        --use-alternate-repository)
            USE_ALTERNATE_REPOSITORY=1
            shift
            ;;
        --version)
            VERSION="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: bash $0 [options]"
            echo ""
            echo "Options:"
            echo "  --architecture STRING           Replace the architecture detected by command 'arch' with the provided STRING"
            echo "  --from-source                   Install from source, instead of downloading a released package"
            echo "  --install-build-dependencies    Install build dependencies"
            echo "  --no-compile                    Do not compile the service executable"
            echo "  --no-install-systemd            Do not install the systemd service"
            echo "  --no-install-udev               Do not install the udev rules definition file"
            echo "  --no-install-run-dependencies   Do not install run dependencies"
            echo "  --no-uninstall-first            Do not remove a previous installation before installing"
            echo "  --run-arguments STRING          Append the provided STRING to the ExecStart command line of the systemd service"
            echo "  --uninstall                     Remove a previous installation and exit"
            echo "  --use-alternate-repository      Download the released package from the alternate repository ($ALTERNATE_REMOTE_REPOSITORY_URL_PREFIX), instead of the default one ($REMOTE_REPOSITORY_URL_PREFIX)"
            echo "  --version STRING                Download the released package of version STRING (default: 'latest')"
            echo "  -h, --help                      Print this message and exit"
            echo ""
            echo "Note: this script must be executed as root, for instance with sudo"
            exit 0
            ;;
        *)
            echo "[ERRO] Unknown option: $1"
            exit 1
            ;;
    esac
done

# Check root
if [[ $EUID -ne 0 ]]; then
    echo "[ERRO] This script must be executed as root, for instance with sudo."
    exit 2
fi

# Check that the architecture is supported, if not compiling the service
if [[ $COMPILE -ne 1 ]]; then
    if [[ $ARCHITECTURE == "volumio_amd64" ]] || [[ $ARCHITECTURE == "volumio_armhf" ]]; then
        echo "[INFO] The installer will use the Volumio-specific build with architecture $ARCHITECTURE"
    elif [[ $ARCHITECTURE == "amd64" ]] || [[ $ARCHITECTURE == "x86_64" ]]; then
        # 64-bit OS on Intel/AMD 64-bit CPU (PC)
        ARCHITECTURE="x86_64"
    elif [[ $ARCHITECTURE == "arm" ]] || [[ $ARCHITECTURE == "armhf" ]] || [[ $ARCHITECTURE == "armv7l" ]] || [[ $ARCHITECTURE == "armv8l" ]]; then
        # 32-bit OS, even on a 64-bit CPU (e.g., Raspberry Pi 3)
        ARCHITECTURE="arm"
    elif [[ $ARCHITECTURE == "aarch64" ]] || [[ $ARCHITECTURE == "arm64" ]]; then
        # 64-bit OS on ARM 64-bit CPU (e.g., Raspberry Pi 5)
        ARCHITECTURE="aarch64"
    else
        echo "[ERRO] Architecture $ARCHITECTURE has no released package."
        echo "[ERRO] Supported architectures are: 'arm', 'arm64', 'x86_64'."
        echo "[ERRO] Please try running this script again compiling from source (remove --no-compile) or overriding the detected architecture with --architecture."
        exit 3
    fi
fi

# If installing from source, the version is the one of the source repository,
# read from its VERSION file, regardless of the --version option
if [[ $FROM_SOURCE -eq 1 ]]; then
    if [[ -f $VERSION_SOURCE_FILE_PATH ]]; then
        VERSION="$(head -n 1 "$VERSION_SOURCE_FILE_PATH")"
    else
        VERSION="unknown"
    fi
fi

# The "devel" version is only available on the alternate remote repository
if [[ $VERSION == "devel" ]] && [[ $USE_ALTERNATE_REPOSITORY -ne 1 ]]; then
    echo "[INFO] Version 'devel' is only available on the alternate repository, which will be used"
    USE_ALTERNATE_REPOSITORY=1
fi

# Use the alternate remote repository, if requested
if [[ $USE_ALTERNATE_REPOSITORY -eq 1 ]]; then
    REMOTE_REPOSITORY_URL_PREFIX="$ALTERNATE_REMOTE_REPOSITORY_URL_PREFIX"
fi

echo "[INFO] Running as:      '$EUID' (root)"
echo "[INFO] Run arguments:   '$RUN_ARGUMENTS'"
echo "[INFO] Architecture:    '$ARCHITECTURE'"
echo "[INFO] Version:         '$VERSION'"

# Check that either curl or wget is present, and that the released package
# can be extracted, if not installing from source
if [[ $FROM_SOURCE -ne 1 ]]; then
    if command -v curl &>/dev/null; then
        DOWNLOADER="curl"
        # -L: follow redirects, needed to download from GitHub
        DOWNLOADER_COMMAND_LINE="curl -f -s -L -o"
    elif command -v wget &>/dev/null; then
        DOWNLOADER="wget"
        DOWNLOADER_COMMAND_LINE="wget -q -O"
    else
        echo "[ERRO] Unable to find curl nor wget to download a released package."
        echo "[ERRO] Please install curl or wget, and try running this script again."
        exit 3
    fi
    echo "[INFO] Downloader:      '$DOWNLOADER'"
    echo "[INFO] Repository:      '$REMOTE_REPOSITORY_URL_PREFIX'"

    for COMMAND in tar bzip2; do
        if ! command -v "$COMMAND" &>/dev/null; then
            echo "[ERRO] Unable to find $COMMAND to extract a released package."
            echo "[ERRO] Please install $COMMAND, and try running this script again."
            exit 3
        fi
    done
fi

# On GitHub, resolve the "latest" version to the actual latest released
# version, since the released packages are named after their actual version:
# .../releases/latest redirects to .../releases/tag/vVERSION
#
# On the alternate remote repository this is not needed,
# since it has the packages of a version literally named "latest"
if [[ $FROM_SOURCE -ne 1 ]] && [[ $VERSION == "latest" ]] && [[ $USE_ALTERNATE_REPOSITORY -ne 1 ]]; then
    LATEST_RELEASE_URL="$REMOTE_REPOSITORY_URL_PREFIX/releases/latest"
    LATEST_RELEASE_REDIRECT_URL=""
    if [[ $DOWNLOADER == "curl" ]]; then
        LATEST_RELEASE_REDIRECT_URL="$(curl -s -L -o /dev/null -w '%{url_effective}' "$LATEST_RELEASE_URL" || true)"
    else
        LATEST_RELEASE_REDIRECT_URL="$(wget -q -S --spider "$LATEST_RELEASE_URL" 2>&1 | sed -n 's/^ *[Ll]ocation: *//p' | tail -n 1 | tr -d '\r' || true)"
    fi
    if [[ $LATEST_RELEASE_REDIRECT_URL =~ /releases/tag/v([A-Za-z0-9._+-]+)$ ]]; then
        VERSION="${BASH_REMATCH[1]}"
        echo "[INFO] Latest version:  '$VERSION'"
    else
        echo "[ERRO] Unable to determine the latest version: '$LATEST_RELEASE_URL' does not redirect to '.../releases/tag/vVERSION'."
        echo "[ERRO] Please specify the version to install with --version."
        exit 3
    fi
fi

# Absolute URL of the released package to be downloaded
# (it depends on the version and on the architecture,
# both possibly specified on the command line),
# and path of the pre-built executable inside the package
#
# The name of the released package is:
#
#   SERVICE_NAME-VERSION-ARCHITECTURE.tar.bz2
#
# where VERSION is:
# - a given version, e.g. "2.0.0";
# - "latest": on GitHub, the actual latest version, which it has been
#   resolved to above; on the alternate remote repository, literally "latest";
# - "devel", not available on GitHub, but only on the alternate
#   remote repository, which is automatically selected for it.
#
# The URL of the released package is:
# - on GitHub:                          .../releases/download/vVERSION/FILENAME
# - on the alternate remote repository: .../pkgs/FILENAME
SERVICE_PACKAGE_FILE_NAME="$SERVICE_NAME-$VERSION-$ARCHITECTURE.tar.bz2"
if [[ $USE_ALTERNATE_REPOSITORY -eq 1 ]]; then
    SERVICE_PACKAGE_SOURCE_URL="$REMOTE_REPOSITORY_URL_PREFIX/pkgs/$SERVICE_PACKAGE_FILE_NAME"
else
    SERVICE_PACKAGE_SOURCE_URL="$REMOTE_REPOSITORY_URL_PREFIX/releases/download/v$VERSION/$SERVICE_PACKAGE_FILE_NAME"
fi
SERVICE_PACKAGE_EXECUTABLE_MEMBER_PATH="$SERVICE_NAME/bin/$SERVICE_EXECUTABLE_FILE_NAME"

# Check that a package manager is present, if installing dependencies
if [[ $INSTALL_BUILD_DEPENDENCIES -eq 1 ]] || [[ $INSTALL_RUN_DEPENDENCIES -eq 1 ]]; then
    if command -v apt &>/dev/null; then
        PACKAGE_MANAGER="apt"
        PACKAGE_MANAGER_COMMAND_LINE="apt install -y -qq"
        PACKAGE_MANAGER_BUILD_DEPENDENCIES="gcc cmake make libasound2-dev libcjson-dev pkg-config"
        PACKAGE_MANAGER_RUN_DEPENDENCIES="libasound2-dev libcjson1"
    elif command -v dnf &>/dev/null; then
        PACKAGE_MANAGER="dnf"
        PACKAGE_MANAGER_COMMAND_LINE="dnf install -y"
        PACKAGE_MANAGER_BUILD_DEPENDENCIES="alsa-lib-devel cjson-devel"
        PACKAGE_MANAGER_RUN_DEPENDENCIES="gcc cmake make alsa-lib-devel cjson-devel pkgconfig"
    elif command -v pacman &>/dev/null; then
        PACKAGE_MANAGER="pacman"
        PACKAGE_MANAGER_COMMAND_LINE="pacman -S --noconfirm"
        PACKAGE_MANAGER_BUILD_DEPENDENCIES="alsa-lib cjson"
        PACKAGE_MANAGER_RUN_DEPENDENCIES="gcc cmake make alsa-lib cjson pkgconf"
    else
        echo "[ERRO] Unable to find a package manager."
        echo "[ERRO] Refer to the documentation to learn how to install the build and/or run dependencies."
        exit 3
    fi
    echo "[INFO] Package manager: '$PACKAGE_MANAGER'"
fi

# Uninstall
if [[ $UNINSTALL -eq 1 ]]; then
    echo "[INFO] Uninstalling service $SERVICE_NAME ..."

    # remove udev rules definition file
    rm -f "$SERVICE_UDEV_RULES_DESTINATION_FILE_PATH"
    udevadm control --reload-rules 2>/dev/null || true

    # stop, disable and remove systemd unit file
    systemctl stop "$SERVICE_NAME" 2>/dev/null || true
    systemctl disable "$SERVICE_NAME" 2>/dev/null || true
    rm -f "$SERVICE_SYSTEMD_UNIT_DESTINATION_FILE_PATH"
    systemctl daemon-reload

    # remove the executable
    rm -f "$SERVICE_EXECUTABLE_DESTINATION_FILE_PATH"

    echo "[INFO] Uninstalling service $SERVICE_NAME ... done"

    if [[ $UNINSTALL_ONLY -eq 1 ]]; then
        echo "[INFO] Option --uninstall specified: exit without installing service $SERVICE_NAME"
        exit 0
    fi
fi

# Install run dependencies
if [[ $INSTALL_RUN_DEPENDENCIES -eq 1 ]]; then
    echo "[INFO] Installing run dependencies ..."
    eval "$PACKAGE_MANAGER_COMMAND_LINE $PACKAGE_MANAGER_RUN_DEPENDENCIES"
    echo "[INFO] Installing run dependencies ... done"
fi

if [[ $FROM_SOURCE -eq 1 ]]; then

    # Install build dependencies
    if [[ $INSTALL_BUILD_DEPENDENCIES -eq 1 ]]; then
        echo "[INFO] Installing build dependencies ..."
        eval "$PACKAGE_MANAGER_COMMAND_LINE $PACKAGE_MANAGER_BUILD_DEPENDENCIES"
        echo "[INFO] Installing build dependencies ... done"
    fi

    if [[ $COMPILE -eq 1 ]]; then
        echo "[INFO] Compiling service executable from source ..."
        cd "$PROJECT_DIRECTORY_PATH/src/alsa"
        cmake -DCMAKE_BUILD_TYPE=rls .
        make
        echo "[INFO] Compiling service executable from source ... done"

        echo "[INFO] Installing service executable ..."
        make install
        echo "[INFO] Installing service executable ... done"
    else

        if [[ ! -f $SERVICE_EXECUTABLE_SOURCE_FILE_PATH ]]; then
            echo "[ERRO] File '$SERVICE_EXECUTABLE_SOURCE_FILE_PATH' does not exist."
            echo "[ERRO] Please try running this script again compiling from source (remove --no-compile)."
            exit 3
        fi
        echo "[INFO] Copying service executable ..."
        cp "$SERVICE_EXECUTABLE_SOURCE_FILE_PATH" "$SERVICE_EXECUTABLE_DESTINATION_FILE_PATH"
        echo "[INFO] Copying service executable ... done"
    fi

else

    echo "[INFO] Downloading released package ..."
    echo "[INFO] Released package URL: '$SERVICE_PACKAGE_SOURCE_URL'"

    # download and extract in a temporary directory, removed on exit,
    # so that nothing is installed unless the released package
    # actually contains an executable
    SERVICE_PACKAGE_TEMPORARY_DIRECTORY_PATH="$(mktemp -d)"
    trap 'rm -rf "$SERVICE_PACKAGE_TEMPORARY_DIRECTORY_PATH"' EXIT
    SERVICE_PACKAGE_DOWNLOADED_FILE_PATH="$SERVICE_PACKAGE_TEMPORARY_DIRECTORY_PATH/$SERVICE_PACKAGE_FILE_NAME"
    SERVICE_EXECUTABLE_EXTRACTED_FILE_PATH="$SERVICE_PACKAGE_TEMPORARY_DIRECTORY_PATH/$SERVICE_PACKAGE_EXECUTABLE_MEMBER_PATH"

    if ! eval "$DOWNLOADER_COMMAND_LINE '$SERVICE_PACKAGE_DOWNLOADED_FILE_PATH' '$SERVICE_PACKAGE_SOURCE_URL'"; then
        echo "[ERRO] Unable to download '$SERVICE_PACKAGE_SOURCE_URL'."
        echo "[ERRO] Please check that version '$VERSION' exists and that it has a released package for architecture '$ARCHITECTURE'."
        exit 3
    fi
    echo "[INFO] Downloading released package ... done"

    echo "[INFO] Extracting pre-built service executable ..."

    # extract only the executable: this fails if the downloaded file
    # is not a tar.bz2 file (e.g., it is an HTML page with an error message),
    # or if it does not contain the executable
    if ! tar -x -j -f "$SERVICE_PACKAGE_DOWNLOADED_FILE_PATH" -C "$SERVICE_PACKAGE_TEMPORARY_DIRECTORY_PATH" "$SERVICE_PACKAGE_EXECUTABLE_MEMBER_PATH" 2>/dev/null; then
        echo "[ERRO] The file downloaded from '$SERVICE_PACKAGE_SOURCE_URL' is not a released package containing '$SERVICE_PACKAGE_EXECUTABLE_MEMBER_PATH'."
        echo "[ERRO] Please check that version '$VERSION' exists and that it has a released package for architecture '$ARCHITECTURE'."
        exit 3
    fi

    # an executable is a regular ELF file, which starts with the bytes 0x7F 'E' 'L' 'F'
    if [[ ! -f $SERVICE_EXECUTABLE_EXTRACTED_FILE_PATH ]] || [[ -L $SERVICE_EXECUTABLE_EXTRACTED_FILE_PATH ]] || [[ "$(head -c 4 "$SERVICE_EXECUTABLE_EXTRACTED_FILE_PATH" | od -A n -t x1 | tr -d ' \n')" != "7f454c46" ]]; then
        echo "[ERRO] The file '$SERVICE_PACKAGE_EXECUTABLE_MEMBER_PATH' in the released package downloaded from '$SERVICE_PACKAGE_SOURCE_URL' is not an executable."
        exit 3
    fi
    echo "[INFO] Extracting pre-built service executable ... done"

    echo "[INFO] Installing service executable ..."
    cp "$SERVICE_EXECUTABLE_EXTRACTED_FILE_PATH" "$SERVICE_EXECUTABLE_DESTINATION_FILE_PATH"
    chown root:root "$SERVICE_EXECUTABLE_DESTINATION_FILE_PATH"
    chmod 755 "$SERVICE_EXECUTABLE_DESTINATION_FILE_PATH"
    echo "[INFO] Installing service executable ... done"
fi

# Make sure the service executable has the execution permission
chmod +x "$SERVICE_EXECUTABLE_DESTINATION_FILE_PATH"

# Make sure the service executable actually runs on this machine
# (e.g., it is for the right architecture, and the libraries it needs
# are installed), before installing the systemd service and the udev rules
echo "[INFO] Checking service executable ..."
SERVICE_EXECUTABLE_CHECK_RETURN_CODE=0
"$SERVICE_EXECUTABLE_DESTINATION_FILE_PATH" --version || SERVICE_EXECUTABLE_CHECK_RETURN_CODE=$?
if [[ $SERVICE_EXECUTABLE_CHECK_RETURN_CODE -ne 0 ]]; then
    echo "[ERRO] Running '$SERVICE_EXECUTABLE_DESTINATION_FILE_PATH --version' failed with return code '$SERVICE_EXECUTABLE_CHECK_RETURN_CODE'."
    echo "[ERRO] The service executable does not work on this machine, and it has been removed."
    echo "[ERRO] Please check the architecture and that the run dependencies are installed, or try compiling from source (--from-source)."
    rm -f "$SERVICE_EXECUTABLE_DESTINATION_FILE_PATH"
    exit 3
fi
echo "[INFO] Checking service executable ... done"

if [[ $INSTALL_SYSTEMD -eq 1 ]]; then
    echo "[INFO] Installing systemd service ..."

    # command line of the service, with the additional run arguments, if any
    SERVICE_COMMAND_LINE="$SERVICE_EXECUTABLE_DESTINATION_FILE_PATH"
    if [[ $RUN_ARGUMENTS != "" ]]; then
        echo "[INFO] Appending additional run arguments: '$RUN_ARGUMENTS'"
        SERVICE_COMMAND_LINE="$SERVICE_COMMAND_LINE $RUN_ARGUMENTS"
    fi

    # generate the systemd unit file
    # NOTE: keep in sync with src/systemd/$SERVICE_SYSTEMD_UNIT_FILE_NAME
    cat > "$SERVICE_SYSTEMD_UNIT_DESTINATION_FILE_PATH" << EOF
# This file is part of the $SERVICE_NAME project

[Unit]
Description=Service exposing ALSA mute/volume controls on an RME ADI-2 device via MIDI
Documentation=https://github.com/pettarin/$SERVICE_NAME
After=sound.target
Before=mpd.service

[Service]
Type=simple
ExecStart=$SERVICE_COMMAND_LINE
Restart=on-failure
RestartPreventExitStatus=159
RestartSec=5

# Security hardening
NoNewPrivileges=yes
ProtectSystem=strict
ProtectHome=yes
PrivateTmp=yes

[Install]
WantedBy=multi-user.target
EOF

    systemctl daemon-reload
    systemctl enable "$SERVICE_NAME"
    systemctl restart "$SERVICE_NAME"
    echo "[INFO] Installing systemd service ... done"
fi

if [[ $INSTALL_UDEV -eq 1 ]]; then
    echo "[INFO] Installing udev rules ..."

    # generate the udev rules definition file
    # NOTE: keep in sync with src/udev/$SERVICE_UDEV_RULES_FILE_NAME
    cat > "$SERVICE_UDEV_RULES_DESTINATION_FILE_PATH" << EOF
# This file is part of the $SERVICE_NAME project
#
# Restart the $SERVICE_NAME service
# every time an RME ADI-2 device is connected,
# ensuring the ALSA virtual mixer is ready to control it.
#
# Note that this also handles the case when the device
# stays physically connected, but it is powered off and then on again.
#
# "2a39" is the USB Vendor ID for RME.

ACTION=="add", SUBSYSTEM=="sound", ATTRS{idVendor}=="2a39", TAG+="systemd", RUN+="/bin/systemctl restart $SERVICE_SYSTEMD_UNIT_FILE_NAME"
EOF
    udevadm control --reload-rules
    udevadm trigger
    echo "[INFO] Installing udev rules ... done"
fi

echo "[INFO] Installation of $SERVICE_NAME complete"
exit 0

