extends SceneTree

func _initialize() -> void:
    call_deferred("run")

func run() -> void:
    if not ClassDB.class_exists("EcoNativeLandscape"):
        push_error("Eco GDExtension was not loaded")
        quit(1)
        return
    var a = ClassDB.instantiate("EcoNativeLandscape")
    var b = ClassDB.instantiate("EcoNativeLandscape")
    var bytes = FileAccess.get_file_as_bytes("res://scenario.eco")
    if bytes.is_empty() or not a.load_checkpoint(bytes):
        push_error("Scenario load failed")
        quit(1)
        return
    if not b.load_checkpoint(a.save_checkpoint()) or not a.step(1) or not b.step(4):
        push_error("Continuation failed")
        quit(1)
        return
    if a.save_checkpoint() != b.save_checkpoint() or a.info()["day"] != "1":
        push_error("Checkpoint mismatch")
        quit(1)
        return
    print("Eco Godot native continuation passed")
    quit(0)
