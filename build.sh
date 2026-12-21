#!/bin/bash
set -e

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

source "$ROOT/setup_env.sh"

APP="${1:-all}"
MODE="${2:-normal}"

build_app()
{
    cd "$ROOT/$1"

    ARGS=(-d build -b nrf52dk/nrf52832 --sysbuild)

    if [[ "$MODE" == "pristine" ]]; then
        ARGS+=(-p always)
    fi

    echo "Building $1..."

    if [[ "$1" == "transmitter" ]]; then
        west build "${ARGS[@]}" \
            -- -Dtransmitter_DTC_OVERLAY_FILE="$PWD/app.overlay"
    else
        west build "${ARGS[@]}"
    fi
}

case "$APP" in
    transmitter|receiver|blinky)
        build_app "$APP"
        ;;
    all)
        build_app transmitter
        build_app receiver
        ;;
    *)
        echo "Usage: $0 [transmitter|receiver|blinky|all] [normal|pristine]"
        exit 1
        ;;
esac

echo "Build completed successfully."
