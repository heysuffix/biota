# Engine integrations

Biota uses the same C++ core in every host. The C interfaces are in `include/eco/native.h`, `include/eco/land_native.h` and `include/eco/system_native.h`. Build native binaries for the target operating system and architecture. The host owns meshes, animation, terrain rendering and object pooling.

## Build the native library

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DECO_BUILD_NATIVE=ON -DBUILD_SHARED_LIBS=OFF
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix install
```

The native binary is `eco_native.dll` on Windows, `libeco_native.so` on Linux and `libeco_native.dylib` on macOS. The Windows import library is `eco_native.lib`. Use matching compiler ABI and architecture for Unreal. Use a single owning thread; all views are copies and invalid indices return a status code. Use `eco_read_cells` or the managed `ReadCells` method for row-major rectangular batches rather than one interop call per tile. Native save buffers contain versioned UTF-8 text, without a terminator. The last tick's events must be consumed before the next tick.

## Unity

Copy `integrations/dotnet/EcoWorld.cs` and `integrations/unity/Ecosystem.cs` into Assets/Scripts. Place the platform binary in Assets/Plugins (configure the architecture and platforms in the Plugin Inspector). Attach Ecosystem to a GameObject. Register species and populate cells after Awake; subscribe to DayAdvanced for rendering updates.

```cs
var grass = Eco.World.DefaultPlant();
var tree = Eco.World.DefaultPlant();
tree.Layer = Eco.Stratum.Canopy;
var g = ecosystem.Simulation.AddPlant(grass);
var t = ecosystem.Simulation.AddPlant(tree);
ecosystem.Simulation.Plant(4, 4, g, 0.3);
ecosystem.Simulation.Plant(4, 4, t, 0.8);
var cell = ecosystem.Simulation.ReadCell(4, 4);
```

The World class uses SafeHandle; dispose manually created worlds. The component disposes its own world on destruction. This source targets Unity desktop platforms; IL2CPP and mobile require platform-specific native binaries and validation.

## Unreal Engine 5

Copy `integrations/unreal/Eco` into the project's Plugins directory. Place the installed `include/eco/native.h` under `Eco/ThirdParty/Eco/include/eco/`. Place native binaries in `Eco/ThirdParty/Eco/Win64`, `Linux` or `Mac`, according to the target. Windows requires both DLL and import library. Rebuild the editor project, enable the plugin, and attach Eco World Component to an actor. Register plants and animals through the Blueprint functions, populate the grid and read individual cells. The component owns the native world until EndPlay. Save/Restore use byte arrays; restore replaces state only on success.

On Linux and macOS, ensure the native library is resolvable by the platform loader in packaged builds. The module rules stage the native dependency for the target platform.

## Godot 4 .NET

Copy the shared EcoWorld.cs and `integrations/godot/Ecosystem.cs` into a Godot .NET project. Attach Ecosystem to a Node. Put the platform native binary alongside the managed output and ensure it is copied into export packages. Register species after _Ready. Connect DayAdvanced from C# to update MultiMesh instances or other visuals. This is a .NET adapter, not a GDScript GDExtension.

## What is tested

The C ABI tests use a real C compiler and run on every platform in CI. Unity, Godot and Unreal adapters ship as source; build them with your editor version. The repository contains no engine assets or binaries.

## Package staging and compatibility

The current adapters require ABI major 1, API revision 2. Build and stage from the same checkout. The full managed API and Blueprint controls expose seasonal routes, region statistics, layer state, hydrology, terrain, weather and ecological disturbances.

After installing the static-core build, run `python tools/stage_engines.py install engine-packages --platform Linux` (or Win64/Mac). This stages three separate source integration layouts and the selected native library. The output is for the architecture used during compilation; it does not cross-compile. Copy the Unity Assets tree or Unreal Plugins tree into your project. Copy Godot sources into the .NET project and configure the native library to be copied alongside the managed output.

Run `python tools/check_adapters.py` to check source declarations. To exercise managed checkpoint continuation, compile a fixture with `python tools/eco_scenario.py examples/landscape.json landscape.eco` and pass the target native library and fixture to the managed test project.

```sh
dotnet run --project tests/managed/Eco.Managed.Tests.csproj --configuration Release -- /path/to/libeco_native.so landscape.eco
```

## Landscape in a browser

Activate the Emscripten SDK and configure `integrations/web` as a separate build. Serve the output directory over HTTP and open `index.html` to load the compiled landscape fixture.

```sh
emcmake cmake -S integrations/web -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
python -m http.server 8000 --directory build-web
```
