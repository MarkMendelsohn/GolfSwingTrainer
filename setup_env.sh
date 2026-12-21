#!/bin/bash

# Golf Swing Trainer
# Nordic nRF Connect SDK v3.4.1
# Mac Mini M2 development environment

export NORDIC_TC=/opt/nordic/ncs/toolchains/97226bad62
export PATH="$NORDIC_TC/bin:$NORDIC_TC/nrfutil/bin:$PATH"

export ZEPHYR_BASE=/opt/nordic/ncs/v3.4.1/zephyr
export ZEPHYR_TOOLCHAIN_VARIANT=zephyr
export ZEPHYR_SDK_INSTALL_DIR="$NORDIC_TC/opt/zephyr-sdk"
export NRFUTIL_HOME="$NORDIC_TC/nrfutil/home"

hash -r

echo "Golf Swing Trainer development environment"
echo "Zephyr: $ZEPHYR_BASE"
echo "Toolchain: $NORDIC_TC"

west --version
python3 --version
nrfutil --version

# Use macOS Git instead of the Nordic bundled Git
alias git='/usr/bin/git'
