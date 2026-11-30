#include "eco_landscape.hpp"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>

using namespace godot;
namespace {
void initialize(ModuleInitializationLevel level){
    if(level==MODULE_INITIALIZATION_LEVEL_SCENE)ClassDB::register_class<EcoNativeLandscape>();
}
void terminate(ModuleInitializationLevel){}
}
extern "C" {
GDExtensionBool GDE_EXPORT eco_library_init(GDExtensionInterfaceGetProcAddress address,
    const GDExtensionClassLibraryPtr library,GDExtensionInitialization* initialization){
    GDExtensionBinding::InitObject init(address,library,initialization);
    init.register_initializer(initialize);
    init.register_terminator(terminate);
    init.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
    return init.init();
}
}
