#!/usr/bin/env bash
# The practice loop's host tests: the option lookup (src/practice_menu.inc) and
# the practice file's layout (src/practice.h), built with the PC's own gcc.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
# A Windows gcc under a path with a space (C:/Users/Brian Le/...) can't find
# its own link files: point it at the short (8.3) name of where it lives.
if command -v cygpath >/dev/null && [[ "$(command -v gcc)" == *" "* ]]; then
    export GCC_EXEC_PREFIX="$(cygpath -m -s "$(dirname "$(command -v gcc)")/..")/lib/gcc/"
fi
gcc -std=gnu11 -Wall -Wextra -Werror -o build/practice_menu_test tests/practice_menu_test.c
./build/practice_menu_test
gcc -std=gnu11 -Wall -Wextra -Werror -Wno-missing-field-initializers -o build/trial_landing_test tests/trial_landing_test.c
./build/trial_landing_test
gcc -std=gnu11 -Wall -Wextra -Werror -Wno-missing-field-initializers -o build/trial_takeover_test tests/trial_takeover_test.c
./build/trial_takeover_test
gcc -std=gnu11 -Wall -Wextra -Werror -Wno-missing-field-initializers -o build/trial_claim_test tests/trial_claim_test.c
./build/trial_claim_test
gcc -std=gnu11 -Wall -Wextra -Werror -o build/css_slots_test tests/css_slots_test.c
./build/css_slots_test
gcc -std=gnu11 -Wall -Wextra -Werror -Wno-missing-field-initializers -o build/trial_lead_test tests/trial_lead_test.c
./build/trial_lead_test
