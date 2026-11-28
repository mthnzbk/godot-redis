@tool
extends EditorPlugin


func _enter_tree() -> void:
	if ClassDB.class_exists(&"RedisClient"):
		print("[GodotRedis] Native GDExtension loaded successfully.")
	else:
		push_warning("[GodotRedis] Native GDExtension binary not loaded. Please build the extension for your platform (see README.md).")


func _exit_tree() -> void:
	pass
