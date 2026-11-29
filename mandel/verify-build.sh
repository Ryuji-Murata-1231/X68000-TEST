#!/usr/bin/env bash
# Additional build/CLI/debug checks; no graphics IOCS are used here.
set -euo pipefail
cd "$(dirname "$0")"
make
make check
make run RUN_ARGS='--help'
timeout 20s run68 mandel.x --check -1.35814260283019 -0.0390835766633972 1.39698386e-10 18868 2
timeout 20s run68 mandel.x --check 0 0 -1 500 2
for args in '0 0 0 500 2' '0 0 1 0 2' '0 0 1 500 0' 'nan 0 1 500 2' '0 0 1 500junk 2' '0 0 1 2147483648 2'; do
    # Intentional word splitting: each fixed test case is five numeric tokens.
    if timeout 20s run68 mandel.x --check $args > /dev/null 2>&1; then
        echo "Invalid arguments unexpectedly succeeded: $args"
        exit 1
    else
        result=$?
        if [ "$result" -ne 1 ]; then
            echo "Invalid arguments returned $result instead of 1: $args"
            exit 1
        fi
    fi
done
echo 'Invalid CLI inputs correctly returned status 1.'
m68k-elf-gdb -q -nx --batch mandel.x.elf -ex 'info address main' -ex 'info line mandel_escape'
m68k-xelf-readelf -h mandel.x.elf
make deploy
python3 -c 'from pathlib import Path; assert Path("mandel.x").read_bytes() == Path("../../shared/mandel.x").read_bytes()'
echo 'Deployed executable matches the build.'
