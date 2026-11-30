#pragma once
#include <eco/land_native.h>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

namespace godot {
class EcoNativeLandscape : public RefCounted {
    GDCLASS(EcoNativeLandscape, RefCounted)
public:
    EcoNativeLandscape() = default;
    ~EcoNativeLandscape() override;
    bool load_checkpoint(const PackedByteArray& frame);
    PackedByteArray save_checkpoint() const;
    bool step(int64_t workers=1);
    Dictionary info() const;
    Array cells(int64_t offset,int64_t count) const;
    void reset();
protected:
    static void _bind_methods();
private:
    eco_land* world_ = nullptr;
    static bool checked(int32_t status);
};
}
