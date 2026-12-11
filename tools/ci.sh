#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# What CI runs. The ground-truth tests skip there: the captures aren't in the repository.
set -eu
cd "$(dirname "$0")/.."
RYZENTOSH_BRIDGE_DIR='' make -s test
make -s kextcheck
make -s kext
make -s q7probe
make -s analyze
