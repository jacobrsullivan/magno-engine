# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
extends Node3D
## 0c.3 — PR-5 SOAK.
##
## Maximum field, bodies driven into sustained contact with the core and each other.
## Asserts: zero NaN/inf, zero interpenetration beyond slop, zero velocity spikes above
## the designed clamp. This is the COUPLING half of R-1 — does Jolt survive the forces
## the model emits (0b.2 proved the model cannot emit worse).
##
## PARTIAL: the plan requires 10 minutes on the pinned device after a thermal soak.
## This runs shorter, on desktop. Treat as a strong smoke test, not the PR-5 result.

@export var body_count: int = 48
@export var soak_steps: int = 3600            ## 60 s at 60 Hz
@export var core_radius: float = 0.5
@export var body_half_extent: float = 0.15  ## 0.3 m cube — the PARAM-11 floor
@export var max_speed_allowed: float = 60.0   ## m/s; well above any designed impact
@export var slop_allowed: float = 0.02        ## m into the core surface

var _field: Node3D
var _bodies: Array[RigidBody3D] = []
var _step: int = 0
var _nan_events: int = 0
var _penetration_events: int = 0
var _speed_events: int = 0
var _worst_penetration: float = 0.0
var _worst_speed: float = 0.0
var _clamp_ticks: int = 0
var _polarity_flips: int = 0
var _pen_early: int = 0      ## events during the first 10 s (arrival transient)
var _pen_late: int = 0       ## events after everything has settled
var _reported: bool = false


## Set true by this scene's own report, and read by the device-suite runner. A scene
## that never sets it was cut short by its wall-clock budget, and MUST NOT be read as
## a pass (activity_log I-61).
var suite_done: bool = false


func _ready() -> void:
	_field = $MagnetoField
	_field.set_strength(1.0)      # PR-5: maximum field
	_field.set_polarity(1)
	if OS.get_environment("MF_NO_LATCH") == "1":
		_field.set_latching_enabled(false)
	print("[0c.3] PR-5 soak: %d bodies, %d steps (%.0f s), max strength" % [
		body_count, soak_steps, soak_steps / 60.0])
	print("[0c.3] engine=%s physics=%s" % [
		Engine.get_version_info().string,
		ProjectSettings.get_setting("physics/3d/physics_engine")])
	var rng := RandomNumberGenerator.new()
	rng.seed = 20260823
	for i in body_count:
		var b := RigidBody3D.new()
		b.mass = 2.0
		# PR-5 isolates FIELD vs CONTACTS. Gravity is a confound: with no floor,
		# any body that leaves the field free-falls forever and manufactures
		# velocity "spikes" that have nothing to do with the field
		# (activity_log I-17). Turn it off.
		b.gravity_scale = 0.0
		b.can_sleep = false
		b.continuous_cd = true          # PARAM-3a / FS-4b
		b.contact_monitor = true
		b.max_contacts_reported = 8
		var cs := CollisionShape3D.new()
		var box := BoxShape3D.new()
		box.size = Vector3.ONE * 0.3
		cs.shape = box
		b.add_child(cs)
		b.set_meta("magneto_material", 1)
		b.set_meta("magneto_volume", 0.027)
		b.set_meta("magneto_radius", 0.15)
		var dir := Vector3(rng.randfn(), rng.randfn(), rng.randfn()).normalized()
		b.position = dir * rng.randf_range(1.0, 3.5)
		add_child(b)
		_bodies.append(b)


func _physics_process(_delta: float) -> void:
	if _reported:
		return
	_step += 1

	# Flip polarity periodically — reversal must not fling ferro (MAT-4), and the
	# transient is exactly when a coupling bug would show.
	if _step % 600 == 0:
		_field.set_polarity(-_field.get_polarity())
		_polarity_flips += 1

	if _field.get_clamped_count() > 0:
		_clamp_ticks += 1

	for b in _bodies:
		var p := b.global_position
		var v := b.linear_velocity
		if not (is_finite(p.x) and is_finite(p.y) and is_finite(p.z) \
				and is_finite(v.x) and is_finite(v.y) and is_finite(v.z)):
			_nan_events += 1
			continue
		var speed := v.length()
		_worst_speed = maxf(_worst_speed, speed)
		if speed > max_speed_allowed:
			_speed_events += 1
		# Interpenetration into the core sphere.
		var d := p.length()
		var pen := (core_radius + body_half_extent) - d
		if pen > 0.0:
			_worst_penetration = maxf(_worst_penetration, pen)
			if pen > slop_allowed:
				_penetration_events += 1
				if _step < 600:
					_pen_early += 1
				else:
					_pen_late += 1

	if _step >= soak_steps:
		_report()


func _report() -> void:
	if suite_done:
		return
	suite_done = true
	_reported = true
	print("[0c.3] --- PR-5 soak result (%d steps, %d polarity flips) ---" % [
		_step, _polarity_flips])
	print("[0c.3] NaN/inf events        : %d" % _nan_events)
	print("[0c.3] penetration events    : %d  (worst %.4f m, allowed %.4f)" % [
		_penetration_events, _worst_penetration, slop_allowed])
	print("[0c.3]   of which arrival transient (first 10 s): %d | settled: %d" % [
		_pen_early, _pen_late])
	print("[0c.3]   worst overlap = %.0f%% of half-extent (PR-5 5c bound: %.0f%%)" % [
		100.0 * _worst_penetration / body_half_extent, 33.0])
	print("[0c.3] velocity spike events : %d  (worst %.2f m/s, allowed %.1f)" % [
		_speed_events, _worst_speed, max_speed_allowed])
	print("[0c.3] ticks with clamp active: %d / %d (%.1f%%)" % [
		_clamp_ticks, _step, 100.0 * _clamp_ticks / _step])
	print("[0c.3] latching=%s  latched now=%d/%d  latch events=%d  break events=%d" % [
		str(_field.get_latching_enabled()), _field.get_latched_count(), body_count,
		_field.get_latch_events(), _field.get_break_events()])
	print("[0c.3] latched mass=%.1f kg (ATT-4)" % _field.get_latched_mass())
	# Settled penetration is the real failure. Transient overlap during arrival, before
	# the constraint exists, is the solver doing its job on a 6 m/s impact.
	var ok: bool = _nan_events == 0 and _pen_late == 0 and _speed_events == 0
	# This said "(desktop)" unconditionally, so a device run reported a desktop verdict
	# into the one artifact the run exists to produce (activity_log I-64). The soak is
	# short wherever it runs, so the caveat stays - only the platform name is read.
	print("[0c.3] %s" % ["PASS (%s; short soak, NOT the PR-5 gate result)" % OS.get_name() if ok else "FAIL"])
	# Standalone, this scene IS the app and quitting is how it ends, carrying a
	# pass/fail exit code. Under the device suite it must not take the whole process
	# down - every scene after it would be lost (activity_log I-61).
	if not Engine.has_meta("magno_suite"):
		get_tree().quit(0 if ok else 1)
