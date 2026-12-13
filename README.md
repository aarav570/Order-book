# Order Book

## Build and test

    cmake -S . -B build
    cmake --build build -j
    ctest --test-dir build --output-on-failure
    python3 evaluate.py . --week 1
