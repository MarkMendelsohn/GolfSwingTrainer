#!/bin/bash
set -e

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

source "$ROOT/setup_env.sh"

TX_SERIAL=682595134
RX_SERIAL=682923190

APP="${1:-all}"

flash_app()
{
    echo "Flashing $1 to board $2..."
    cd "$ROOT/$1"
    west flash -d build --dev-id "$2"
}

case "$APP" in
    transmitter)
        flash_app transmitter "$TX_SERIAL"
        ;;
    receiver)
        flash_app receiver "$RX_SERIAL"
        ;;
    all)
        flash_app transmitter "$TX_SERIAL"
        flash_app receiver "$RX_SERIAL"
        ;;
    *)
        echo "Usage: $0 [transmitter|receiver|all]"
        exit 1
        ;;
esac

echo "Flashing completed successfully."
