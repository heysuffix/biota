cmake_minimum_required(VERSION 3.16)
project(EcoLandscapeWeb LANGUAGES CXX)
if(NOT EMSCRIPTEN)
  message(FATAL_ERROR "Configure with emcmake and the Emscripten SDK")
endif()
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
add_executable(eco_land_wasm "${ROOT}/src/landscape.cpp" "${ROOT}/src/land_native.cpp")
target_compile_features(eco_land_wasm PRIVATE cxx_std_17)
target_include_directories(eco_land_wasm PRIVATE "${ROOT}/include")
target_compile_definitions(eco_land_wasm PRIVATE ECO_NATIVE_BUILD)
target_compile_options(eco_land_wasm PRIVATE -fexceptions)
target_link_options(eco_land_wasm PRIVATE
  --no-entry -fexceptions -sMODULARIZE=1 -sEXPORT_ES6=1 -sWASM_BIGINT=1
  -sENVIRONMENT=worker,node -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=1073741824
  "-sEXPORTED_FUNCTIONS=['_malloc','_free','_eco_land_abi','_eco_land_error','_eco_land_load','_eco_land_destroy','_eco_land_get_info','_eco_land_step','_eco_land_replay','_eco_land_save','_eco_land_read_cells']"
  "-sEXPORTED_RUNTIME_METHODS=['HEAPU8','UTF8ToString']")
set_target_properties(eco_land_wasm PROPERTIES SUFFIX ".mjs")
foreach(asset IN ITEMS landscape-host.mjs landscape-worker.mjs index.html)
  configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${asset}" "${CMAKE_CURRENT_BINARY_DIR}/${asset}" COPYONLY)
endforeach()
