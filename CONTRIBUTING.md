# Contributing

Thanks for taking a look. Issues and pull requests are both welcome.

## Reporting a bug

Include your OS, compiler, engine (if any) and the smallest scenario or snippet that shows the problem. If a checkpoint reproduces it, attach the `.eco` file.

## Building and testing

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DECO_REQUIRE_PYTHON_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

To also build the SDK, install it and test the installed C and C++ consumers in one go:

```sh
python3 tools/check_sdk.py /path/outside/the/repo --jobs 4
```

The managed tests need the .NET 8 SDK:

```sh
dotnet run --project tests/managed/Eco.Managed.Tests.csproj -c Release -- path/to/libeco_native.so path/to/landscape.eco
```

## Pull requests

- Keep changes focused. One fix or feature per PR.
- Add or update a test for any behavior change.
- Don't change a save format without bumping its version and keeping the old loader working.
- Results must stay deterministic: no unordered iteration, wall-clock time or unseeded randomness in the simulation path.

By contributing you agree that your work is released under the [MIT License](LICENSE).
