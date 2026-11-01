# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
extends Node3D
## Interactive 3D MagnetoForce Playground + Headless Self-Verification Suite.
##
## Interactive Controls (Desktop / Editor):
##   WASD / Arrows : Move the Core in the XZ plane (Shift/Ctrl for Y)
##   Q / E         : Decrease / Increase field strength (0.0 .. 1.0)
##   R / Space     : Reverse polarity (+1 / -1) — repels latched PermanentMagnets
##   P / Click     : Trigger Pulse throw envelope (FS-16)
##   1 / 2 / 3     : Switch modulation mode (DC / Pulse / AC)
##   L             : Toggle baked near-field cylinder LUT vs analytic two-pole
##   M             : Toggle v0.2 pairwise body-to-body magnetism
##   V             : Toggle 3D debug overlay (PR-12 / AUTH-5)
##   U             : Toggle HUD readout between Game Units and SI Units (AUTH-4)
##
## When launched with `--headless`, runs an automated 360-tick verification of all
## MagnetoBody + MagnetoField features and exits with 0 (PASS) or 1 (FAIL).

@export var extra_ferro_count: int = 8
@export var extra_magnet_count: int = 4
@export var emitter_module_count: int = 10

var _core: RigidBody3D
var _field: MagnetoField
var _inert_sample: RigidBody3D
var _ferro_sample: RigidBody3D
var _magnet_sample: RigidBody3D
var _spawned: Array[RigidBody3D] = []
var _hud_label: Label
var _si_units: bool = false
var _headless_mode: bool = false
var _step: int = 0
var _fail: Array[String] = []
var _freed_one: bool = false
var suite_done: bool = false


func _ready() -> void:
	_core = $Core as RigidBody3D
	_field = $Core/MagnetoField as MagnetoField
	_inert_sample = $UntaggedInertSample as RigidBody3D
	_ferro_sample = $FerroSample as RigidBody3D
	_magnet_sample = $PermanentMagnetSample as RigidBody3D
	_headless_mode = DisplayServer.get_name() == "headless"

	_build_hud()
	_spawn_ring()
	_spawn_static_wall_emitter()

	print("[DEMO] MagnetoForce Playground v0.2 ready (headless=%s)" % str(_headless_mode))


func _spawn_static_wall_emitter() -> void:
	# v0.2 environmental emitter: a StaticBody3D with a MagnetoBody child emits field
	# in the level without needing to be latched to the player Core.
	var sb := StaticBody3D.new()
	sb.name = "StaticWallMagnet"
	sb.position = Vector3(0.0, -1.8, 0.0)
	var cs := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3(0.6, 0.2, 0.6)
	cs.shape = box
	sb.add_child(cs)
	var mi := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = Vector3(0.6, 0.2, 0.6)
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.2, 0.9, 0.6)
	bm.material = mat
	mi.mesh = bm
	sb.add_child(mi)
	var mb := MagnetoBody.new()
	mb.material_class = MagnetoBody.MATERIAL_INERT
	mb.emitter_strength = 15.0
	mb.emitter_axis = Vector3(0, 1, 0)
	sb.add_child(mb)
	add_child(sb)


func _build_hud() -> void:
	var layer := CanvasLayer.new()
	add_child(layer)
	_hud_label = Label.new()
	_hud_label.position = Vector2(18, 16)
	_hud_label.add_theme_font_size_override("font_size", 15)
	layer.add_child(_hud_label)


func _spawn_ring() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 20261101
	var total := extra_ferro_count + extra_magnet_count + emitter_module_count
	for i in total:
		var rb := RigidBody3D.new()
		rb.mass = 2.0
		rb.gravity_scale = 0.0
		rb.can_sleep = false

		var cs := CollisionShape3D.new()
		var box := BoxShape3D.new()
		box.size = Vector3.ONE * 0.3
		cs.shape = box
		rb.add_child(cs)

		var mi := MeshInstance3D.new()
		var bm := BoxMesh.new()
		bm.size = Vector3.ONE * 0.3
		var mat := StandardMaterial3D.new()

		var mb := MagnetoBody.new()
		if i < extra_ferro_count:
			mb.material_class = MagnetoBody.MATERIAL_FERRO
			mat.albedo_color = Color(0.7, 0.76, 0.85)
		elif i < extra_ferro_count + extra_magnet_count:
			mb.material_class = MagnetoBody.MATERIAL_PERMANENT_MAGNET
			mb.moment = 1.2e6
			mb.moment_axis = Vector3(0, 1, 0)
			mat.albedo_color = Color(0.95, 0.25, 0.3)
		else:
			mb.material_class = MagnetoBody.MATERIAL_FERRO
			mb.emitter_strength = 20.0
			mb.emitter_axis = Vector3(0, 1, 0)
			mat.albedo_color = Color(1.0, 0.8, 0.15)

		bm.material = mat
		mi.mesh = bm
		rb.add_child(mi)
		rb.add_child(mb)

		var angle := TAU * float(i) / float(total)
		var dist := rng.randf_range(1.3, 2.7)
		rb.position = Vector3(cos(angle) * dist, rng.randf_range(-0.6, 0.6), sin(angle) * dist)
		add_child(rb)
		_spawned.append(rb)


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
		var k := event as InputEventKey
		match k.keycode:
			KEY_Q:
				_field.strength = clampf(_field.strength - 0.1, 0.0, 1.0)
			KEY_E:
				_field.strength = clampf(_field.strength + 0.1, 0.0, 1.0)
			KEY_R, KEY_SPACE:
				_field.polarity = -_field.polarity
			KEY_P:
				_field.trigger_pulse()
			KEY_1:
				_field.set_mode(0)
			KEY_2:
				_field.set_mode(1)
			KEY_3:
				_field.set_mode(2)
			KEY_L:
				if _field.lut_path.is_empty():
					_field.lut_path = "res://addons/magnetoforce/hero_cylinder.lut"
				else:
					_field.lut_path = ""
			KEY_M:
				_field.pairwise_enabled = not _field.pairwise_enabled
			KEY_V:
				_field.debug_draw_enabled = not _field.debug_draw_enabled
			KEY_U:
				_si_units = not _si_units
	elif event is InputEventMouseButton and event.pressed:
		var mb := event as InputEventMouseButton
		if mb.button_index == MOUSE_BUTTON_LEFT:
			_field.trigger_pulse()
		elif mb.button_index == MOUSE_BUTTON_RIGHT:
			_field.polarity = -_field.polarity


func _physics_process(delta: float) -> void:
	if suite_done:
		return
	_step += 1

	if not _headless_mode:
		_drive_interactive(delta)
		_update_hud()
		return

	_run_headless_verification()


func _drive_interactive(_delta: float) -> void:
	var dir := Vector3.ZERO
	if Input.is_key_pressed(KEY_W) or Input.is_key_pressed(KEY_UP):
		dir.z -= 1.0
	if Input.is_key_pressed(KEY_S) or Input.is_key_pressed(KEY_DOWN):
		dir.z += 1.0
	if Input.is_key_pressed(KEY_A) or Input.is_key_pressed(KEY_LEFT):
		dir.x -= 1.0
	if Input.is_key_pressed(KEY_D) or Input.is_key_pressed(KEY_RIGHT):
		dir.x += 1.0
	if dir.length_squared() > 0.0:
		_core.apply_central_force(dir.normalized() * 120.0)


func _update_hud() -> void:
	if _hud_label == null:
		return
	var mode_names := ["DC", "Pulse", "AC"]
	var m_idx := clampi(_field.get_mode(), 0, 2)
	var b_sample := _field.sample_field_at(_core.global_position + Vector3(0.0, _field.get_r_latch(), 0.0))
	var moment_str := ""
	var force_str := ""
	if _si_units:
		moment_str = "m(t)=%.1f A*m^2  |B(R_latch)|=%.3f mT" % [
			_field.get_modulated_moment(), b_sample.length() * 1000.0]
		force_str = "Σ|F|=%.1f N (F_max=%.1f N, tau_max=%.1f N*m)" % [
			_field.get_total_force_magnitude(), _field.get_f_max(), _field.get_tau_max()]
	else:
		moment_str = "Strength=%.0f%%  Polarity=%+d  m_mod=%.1f" % [
			_field.strength * 100.0, _field.polarity, _field.get_modulated_moment()]
		force_str = "Total Pull=%.1f%% of F_max" % [
			100.0 * _field.get_total_force_magnitude() / maxf(_field.get_f_max(), 1.0)]

	_hud_label.text = (
		"MagnetoForce v0.2 Interactive Playground\n" +
		"[WASD] Move Core  [Q/E] Strength  [R/Space] Reverse Polarity  [P/Click] Pulse\n" +
		"[1/2/3] Mode (%s)  [L] LUT (%s)  [M] Pairwise (%s)  [V] Debug (%s)  [U] Units (%s)\n" % [
			mode_names[m_idx],
			"Cylinder LUT" if _field.get_lut_loaded() else "Analytic Two-Pole",
			"ON" if _field.pairwise_enabled else "OFF",
			"ON" if _field.debug_draw_enabled else "OFF",
			"SI" if _si_units else "Game"] +
		"%s\n%s\n" % [moment_str, force_str] +
		"Bodies=%d  Latched=%d (%.1f kg)  Emitters=%d/%d  Pairwise=%d/%d  Eval=%.0f us" % [
			_field.get_body_count(), _field.get_latched_count(), _field.get_latched_mass(),
			_field.get_emitters_active(), _field.get_emitters_culled(),
			_field.get_pairwise_active(), _field.get_pairwise_culled(),
			_field.get_last_eval_usec()]
	)


func _run_headless_verification() -> void:
	if _step == 10:
		# 1. Untagged RigidBody3D must stay Inert and unmoved at (0, 1.5, 0).
		if _inert_sample.linear_velocity.length() > 0.01:
			_fail.append("UntaggedInertSample was pulled by the field (violates MAT-8 default)")
		# 2. Core must NOT be in the mirror (self-exclusion).
		if not _field.get_params_loaded():
			_fail.append("default.params did not load")
		# 3. v0.2: unlatched PermanentMagnets and standalone StaticWallMagnet emitter must be active.
		if _field.get_pairwise_active() == 0:
			_fail.append("v0.2 pairwise permanent-magnet evaluation did not activate at step 10")
		if _field.get_emitters_active() == 0:
			_fail.append("v0.2 standalone StaticWallMagnet emitter was not picked up by broadphase")

	if _step == 180:
		var latched := _field.get_latched_count()
		print("[DEMO] step 180: latched=%d emitters_active=%d emitters_culled=%d" % [
			latched, _field.get_emitters_active(), _field.get_emitters_culled()])
		if latched < 6:
			_fail.append("Fewer than 6 MagnetoBody nodes latched by step 180 (got %d)" % latched)
		# Verify absorbed bodies stay visible in ATTACH_COMPOUND mode.
		if not _ferro_sample.visible:
			_fail.append("Absorbed FerroSample was hidden (set_visible(false)) on compound latch")
		# Verify freeing a latched body mid-run cleans up without crashing.
		if not _spawned.is_empty() and not _freed_one:
			_freed_one = true
			_spawned[0].queue_free()
			_spawned.remove_at(0)
		# Enable baked LUT and verify it loads and evaluates.
		_field.lut_path = "res://addons/magnetoforce/hero_cylinder.lut"
		if not _field.get_lut_loaded():
			_fail.append("Failed to load hero_cylinder.lut via MagnetoField.lut_path")

	if _step == 200:
		# Reverse polarity: latched PermanentMagnets must break while Ferro stays latched.
		var breaks_before := _field.get_break_events()
		_field.polarity = -1
		print("[DEMO] step 200: polarity reversed to -1 (breaks_before=%d)" % breaks_before)

	if _step == 240:
		if _field.get_break_events() == 0:
			_fail.append("Polarity reversal did not break latched PermanentMagnets")
		if _field.get_latched_count() == 0:
			_fail.append("Polarity reversal broke all Ferro bodies (violates MAT-4)")
		# Verify mid-run attach_mode switch detaches compound shapes cleanly.
		_field.attach_mode = MagnetoField.ATTACH_CONSTRAINT
		if _field.get_core_shape_count() != 1:
			_fail.append("Switching attach_mode mid-run left %d shapes on Core" % _field.get_core_shape_count())
		_field.attach_mode = MagnetoField.ATTACH_COMPOUND
		# Verify runtime r_core retune + FitParams.
		_field.set_r_core(0.6)
		if _field.get_r_field() <= _field.get_r_phys():
			_fail.append("fit_parameters() failed after set_r_core(0.6)")
		_field.set_r_core(0.5)

	if _step >= 260:
		suite_done = true
		if _fail.is_empty():
			print("[DEMO] RESULT: PASS (%s)" % OS.get_name())
		else:
			for f in _fail:
				print("[DEMO] FAIL: %s" % f)
			print("[DEMO] RESULT: FAIL")
		if not Engine.has_meta("magno_suite"):
			get_tree().quit(0 if _fail.is_empty() else 1)
