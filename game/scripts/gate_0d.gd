# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
extends Node3D
## 0d — VERTICAL SLICE AND PHASE 0 GATE.
##
## 0d.1: player strength / polarity / axis control (PR-2) + frame-time HUD (AUTH-8).
## 0d.3: Phase 0 exit criterion 1 — 40 ferro cubes slam into the core at 60 FPS
##       without explosions.
##
## PR-5 is checked by its reworded criteria: settled penetration must be zero (5b),
## transient overlap bounded by PARAM-11 (5c), no NaN (5a), no velocity spikes (5d),
## clamp activation a few percent (5e).
##
## PARTIAL on desktop: PERF-1 says the editor and dev machine are never valid gate
## measurements. Frame numbers here are directional; the verdict is not the gate.

@export var cube_count: int = 40
@export var cube_size: float = 0.3
@export var body_half_extent: float = 0.15
@export var core_radius: float = 0.5
@export var run_steps: int = 3600
@export var max_speed_allowed: float = 60.0

var _field: Node3D
var _bodies: Array[RigidBody3D] = []
var _step: int = 0
var _hud_pending: String = ""
var _phys_ms: PackedFloat32Array = PackedFloat32Array()
var _frame_ms: PackedFloat32Array = PackedFloat32Array()
var _mf_us: PackedFloat32Array = PackedFloat32Array()
var _nan: int = 0
var _spikes: int = 0
var _pen_early: int = 0
var _pen_late: int = 0
var _worst_pen: float = 0.0
var _worst_speed: float = 0.0
var _clamp_ticks: int = 0
var _done: bool = false
var _hud_next: int = 600


## Set true by this scene's own report, and read by the device-suite runner. A scene
## that never sets it was cut short by its wall-clock budget, and MUST NOT be read as
## a pass (activity_log I-61).
var suite_done: bool = false


func _ready() -> void:
	_field = $MagnetoField
	print("[0d] vertical slice: %d ferro cubes, %.2f m, slam-in from range" % [
		cube_count, cube_size])
	if OS.get_environment("MF_ATTACH") == "constraint":
		_field.set_attach_mode(0)
	print("[0d] attach_mode=%s" % ["Constraint", "Compound"][_field.get_attach_mode()])
	print("[0d] engine=%s physics=%s" % [
		Engine.get_version_info().string,
		ProjectSettings.get_setting("physics/3d/physics_engine")])
	var rng := RandomNumberGenerator.new()
	rng.seed = 20260823
	for i in cube_count:
		var b := RigidBody3D.new()
		b.mass = 2.0
		b.gravity_scale = 0.0        # isolate the field (PR-5 is field vs contacts)
		b.can_sleep = false          # PERF-13
		b.continuous_cd = true       # PARAM-3a / FS-4b
		b.contact_monitor = true
		b.max_contacts_reported = 8
		var cs := CollisionShape3D.new()
		var box := BoxShape3D.new()
		box.size = Vector3.ONE * cube_size
		cs.shape = box
		b.add_child(cs)
		b.set_meta("magneto_material", 1)
		b.set_meta("magneto_volume", cube_size * cube_size * cube_size)
		b.set_meta("magneto_radius", body_half_extent)
		# Start out near the field edge so this is a genuine slam-in, not a settle.
		var dir := Vector3(rng.randfn(), rng.randfn(), rng.randfn()).normalized()
		b.position = dir * rng.randf_range(3.4, 3.9)
		add_child(b)
		_bodies.append(b)


## 0d.1 — PR-2: the player continuously sets strength, polarity and axis.
## Driven on a schedule here so the gate is reproducible; the same setters are what
## an input map would call.
func _drive_player_input() -> void:
	var t := _step / 60.0
	_field.set_strength(clampf(0.35 + 0.65 * sin(t * 0.4) * sin(t * 0.4), 0.0, 1.0))
	if _step % 900 == 0 and _step > 0:
		_field.set_polarity(-_field.get_polarity())
	# Axis control: precess the field axis so alignment torque is exercised.
	rotate_y(0.35 * (1.0 / 60.0))


func _physics_process(_delta: float) -> void:
	if _done:
		return
	_step += 1
	_drive_player_input()

	_phys_ms.append(float(
		Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS)) * 1000.0)
	_mf_us.append(float(_field.get_last_eval_usec() + _field.get_last_apply_usec()))
	if _field.get_clamped_count() > 0:
		_clamp_ticks += 1

	for b in _bodies:
		var p := b.global_position
		var v := b.linear_velocity
		if not (is_finite(p.x) and is_finite(p.y) and is_finite(p.z) \
				and is_finite(v.x) and is_finite(v.y) and is_finite(v.z)):
			_nan += 1
			continue
		var sp := v.length()
		_worst_speed = maxf(_worst_speed, sp)
		if sp > max_speed_allowed:
			_spikes += 1
		var pen := (core_radius + body_half_extent) - p.length()
		if pen > 0.0:
			_worst_pen = maxf(_worst_pen, pen)
			# PR-5 5b/5c: settled vs arrival transient.
			# PR-5 5c: 50% of half-extent, an evidence-based tripwire (I-28).
			if pen > body_half_extent * 0.5:
				if _step < 900:
					_pen_early += 1
				else:
					_pen_late += 1

	# AUTH-8 frame-time HUD. Headless prints; on device this is the on-screen overlay.
	#
	# QUEUED here and printed from _process, never printed here. On device print() is a
	# flash write to user://logs/, and a write inside the physics tick lands inside
	# TIME_PHYSICS_PROCESS - which is the metric. Six in-tick prints per run cost this
	# scene a 17.88 ms max and exactly 60 breaching samples out of 3600, while
	# static_clump, which has no in-tick print, breached 0 of 600 in the same launch
	# (activity_log I-73). PERF-6 excludes the overlay from the budget; this keeps the
	# instrument from writing itself into the measurement.
	if _step >= _hud_next:
		_hud_next += 600
		_hud_pending = "[0d][HUD] t=%4.1fs  phys %5.2f ms  MagnetoForce %5.1f us  bodies=%d  latched=%d  strength=%.2f  pol=%+d" % [
			_step / 60.0, _phys_ms[_phys_ms.size() - 1], _mf_us[_mf_us.size() - 1],
			_field.get_body_count(), _field.get_latched_count(),
			_field.get_strength(), _field.get_polarity()]

	if _step >= run_steps:
		_report()


func _process(delta: float) -> void:
	if not _done:
		_frame_ms.append(delta * 1000.0)
	# Flush the HUD line here, on the render frame, outside the measured physics step.
	if _hud_pending != "":
		print(_hud_pending)
		_hud_pending = ""


func _pct(a: PackedFloat32Array, q: float) -> float:
	if a.is_empty():
		return 0.0
	var s := a.duplicate()
	s.sort()
	return s[mini(int(s.size() * q), s.size() - 1)]


func _report() -> void:
	_done = true
	suite_done = true
	var pen_pct := 100.0 * _worst_pen / body_half_extent
	print("\n[0d] ===== PHASE 0 EXIT CRITERION 1 =====")
	print("[0d] %d ferro cubes, slam-in, %d steps (%.0f s)" % [
		cube_count, _step, _step / 60.0])
	print("[0d] physics step   p50 %5.2f ms | p95 %5.2f ms   (budget 5.0 ms)" % [
		_pct(_phys_ms, 0.50), _pct(_phys_ms, 0.95)])
	print("[0d] MagnetoForce   p50 %5.1f us | p95 %5.1f us   (budget 1000 us)" % [
		_pct(_mf_us, 0.50), _pct(_mf_us, 0.95)])
	# Context for the p95 above, not a filter: PERF-4 keeps the metric at p95 and treats
	# spikes as failures. But p95 alone cannot tell one host stall from real sustained
	# pressure - see activity_log I-68 - so report the max and how many samples actually
	# breached. A handful with a large max means interference; many means a breach.
	var phys_over: int = 0
	for v in _phys_ms:
		if v > 5.0:
			phys_over += 1
	print("[0d] spread: phys max %5.2f ms | %d of %d samples over 5.0 ms (%.1f%%)" % [
		_pct(_phys_ms, 1.0), phys_over, _phys_ms.size(),
		100.0 * float(phys_over) / float(max(1, _phys_ms.size()))])
	print("[0d] --- PR-5 ---")
	print("[0d] 5a NaN/inf events        : %d   (bound 0)" % _nan)
	print("[0d] 5b SETTLED penetration   : %d   (bound 0)" % _pen_late)
	print("[0d] 5c transient overlap     : %.0f%% of half-extent   (bound 50%%)" % pen_pct)
	print("[0d] 5d velocity spikes       : %d   (worst %.1f m/s, bound %.0f)" % [
		_spikes, _worst_speed, max_speed_allowed])
	print("[0d] 5e clamp activation      : %.1f%%   (bound: a few %%)" % [
		100.0 * _clamp_ticks / _step])
	print("[0d] latched %d/%d  latch events=%d  break events=%d  assembly mass=%.1f kg" % [
		_field.get_latched_count(), cube_count, _field.get_latch_events(),
		_field.get_break_events(), _field.get_latched_mass()])
	print("[0d] attach_mode=%s  our bookkeeping=%d  GODOT core shape count=%d" % [
		["Constraint", "Compound"][_field.get_attach_mode()],
		_field.get_compound_shape_count(), _field.get_core_shape_count()])

	var pr5: bool = _nan == 0 and _pen_late == 0 and _spikes == 0 and pen_pct <= 50.0
	var perf: bool = _pct(_phys_ms, 0.95) <= 5.0 and _pct(_mf_us, 0.95) <= 1000.0
	print("[0d] PR-5: %s | performance: %s" % [
		"PASS" if pr5 else "FAIL", "WITHIN BUDGET" if perf else "OVER BUDGET"])
	print("[0d] criterion 1: %s" % ["PASS (%s)" % OS.get_name() if (pr5 and perf) else "FAIL"])
	print("[0d] NOT the gate — PERF-1 requires the pinned device, post-thermal-soak.")
	# Standalone, this scene IS the app and quitting is how it ends, carrying a
	# pass/fail exit code. Under the device suite it must not take the whole process
	# down - every scene after it would be lost (activity_log I-61).
	if not Engine.has_meta("magno_suite"):
		get_tree().quit(0 if (pr5 and perf) else 1)
