#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
bin=$(mktemp)
trap 'rm -f "$bin"' EXIT
cc -std=c11 -O2 -Wall -Wextra -Werror \
  -I native/tests/fake_oneclick -I native/tests/fake_zoo_partition -I native/main \
  native/main/native_storage.c native/tests/test_oneclick_storage.c -o "$bin"
for scenario in B M D R L W P; do "$bin" "$scenario"; done

# Same partition/failure fixtures with FRESH_AUTO_BLANK compiled out.
cc -std=c11 -O2 -Wall -Wextra -Werror \
  -DCONFIG_MEDVE_NATIVE_FRESH_PROVISIONING=1 -DCONFIG_MEDVE_NATIVE_FRESH_AUTO_BLANK=0 \
  -I native/tests/fake_oneclick -I native/tests/fake_zoo_partition -I native/main \
  native/main/native_storage.c native/tests/test_oneclick_storage.c -o "$bin"
for scenario in B M D R L W P T; do "$bin" "$scenario"; done
