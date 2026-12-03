#!/bin/bash
#
# This file is part of the alsa-rme-adi2-volume-control project
#
# Remove a previous installation of the service:
# this script simply runs the install.sh script,
# located in the same directory, with the --uninstall option.
#
# To print the usage message, run: bash uninstall.sh --help
#
set -euo pipefail

# Script directory absolute path
SCRIPT_DIRECTORY_PATH="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# Install script absolute path
INSTALL_SCRIPT_FILE_PATH="$SCRIPT_DIRECTORY_PATH/install.sh"

# Parse arguments
while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help)
            echo "Usage: bash $0 [options]"
            echo ""
            echo "Remove a previous installation of the service: the systemd service,"
            echo "the udev rules definition file, and the service executable."
            echo ""
            echo "Options:"
            echo "  -h, --help      Print this message and exit"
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

if [[ ! -f $INSTALL_SCRIPT_FILE_PATH ]]; then
    echo "[ERRO] File '$INSTALL_SCRIPT_FILE_PATH' does not exist."
    exit 3
fi

exec bash "$INSTALL_SCRIPT_FILE_PATH" --uninstall
