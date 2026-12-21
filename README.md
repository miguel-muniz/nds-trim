# ndstrim

Trim Nintendo DS, DSi-enhanced and DSi-exclusive cartridge images. Run from this folder on macOS or Linux.

    ./build/ndstrim -n "Game.nds"
    ./build/ndstrim "Game.nds"
    ./build/ndstrim *.nds

On Windows use `.\build\Release\ndstrim.exe` (Visual Studio) and explicit file paths. Preview with -n or --dry-run.
By default, each copy goes beside its input as `Game.trimmed.nds`.
Use `-s` or `--suffix` to set the text before `.nds` for all inputs.
Include the leading space inside the quotes for `Game (T).nds`.

    ./build/ndstrim --suffix " (T)" "Game.nds"
    ./build/ndstrim -s " (T)" *.nds

The suffix must be nonempty and cannot contain slashes, backslashes or colons.
 Existing files are never overwritten.
Savings compare file sizes. Keeping both copies consumes extra disk space.

## Safety and compatibility

Only use unpacked files. The tool checks header CRC and section bounds, reserves
136 bytes beyond the declared end, rounds up to 512 bytes and requires a uniform
FF or 00 tail. For DSi cartridges, the tool checks the combined size at 0x210 against the
programs, digest regions, hash tables, banner and modcrypt ranges. If the size
is zero it uses the furthest declared end, including the legacy DS area.
Images without DSi program data or with inconsistent bounds are skipped.
DSiWare packages are outside the scope of this tool. These checks cannot
guarantee compatibility. Keep originals for archival checksums and test copies before use.
Exit codes are 0 for success including no savings, 1 for any failed input, 2 for invalid usage.

## Build

Use CMake and a C++17 compiler (Apple Clang, GCC or MSVC).

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

The executable is in build or build/Release depending on generator.
On macOS you can also build directly.

    mkdir -p build
    clang++ -std=c++17 -O3 src/ndstrim.cpp -o build/ndstrim

## Tests

With Python 3 available at configure time, run the synthetic CLI tests through CTest.

    cd build
    ctest -C Release --output-on-failure
    cd ..

Or run the tests directly from the project root.

    python3 tests/test_cli.py ./build/ndstrim

Format reference: https://problemkaputt.de/gbatek.htm (DS Cartridge Header)
