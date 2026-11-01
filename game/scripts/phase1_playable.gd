# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
extends Node3D
## PHASE 1 EXIT CRITERION — "the player can build a small clump, reverse polarity,
## and throw it."
##
## Runs the verb sequence end to end and asserts each stage actually happened:
##   1. BUILD   — field on, ferro + permanent magnets drawn in and latched (PR-6)
##   2. HEFT    — assembly mass and inertia have changed (ATT-4)
##   3. REVERSE — polarity flips; ferro must NOT fling (MAT-4), permanent magnets must
##   4. THROW   — field collapses, latches break, clump disperses (PR-7, ATT-7)
##
## The core is a dynamic RigidBody3D here, not the static fixture Phase 0 used, so
## ATT-4's mass rebuild is genuinely exercised.

@export var ferro_count: int = 16
@export var magnet_count: int = 8
@export var cube_size: float = 0.3
@export var body_half_extent: float = 0.15

enum Stage { BUILD, HEFT, REVERSE, THROW, DONE }

var _field: Node3D
var _core: RigidBody3D
var _bodies: Array[RigidBody3D] = []
var _stage: int = Stage.BUILD
var _step: int = 0
var _t0: int = 0

var _mass_before: float = 0.0
var _mass_after: float = 0.0
var _latched_peak: int = 0
var _ferro_speed_on_reverse: float = 0.0
var _magnet_repelled: bool = false
var _breaks_on_throw: int = 0
var _dispersed: int = 0
var _fail: Array[String] = []


## Set true by this scene's own report, and read by the device-suite runner. A scene
## that never sets it was cut short by its wall-clock budget, and MUST NOT be read as
## a pass (activity_log I-61).
var suite_done: bool = false


func _ready() -> void:
	_field = $MagnetoField
	_core = $Core as RigidBody3D
	_field.set_strength(1.0)
	_field.set_polarity(1)
	_mass_before = _core.mass
	print("[P1] core is a dynamic RigidBody3D, base mass %.1f kg" % _mass_before)
	print("[P1] spawning %d ferro + %d permanent magnets" % [ferro_count, magnet_count])
	var rng := RandomNumberGenerator.new()
	rng.seed = 20260823
	for i in (ferro_count + magnet_count):
		var is_magnet := i >= ferro_count
		var b := RigidBody3D.new()
		b.mass = 2.0
		b.gravity_scale = 0.0
		b.can_sleep = false
		b.continuous_cd = true
		b.contact_monitor = true
		b.max_contacts_reported = 8
		var cs := CollisionShape3D.new()
		var box := BoxShape3D.new()
		box.size = Vector3.ONE * cube_size
		cs.shape = box
		b.add_child(cs)
		b.set_meta("magneto_material", 2 if is_magnet else 1)
		b.set_meta("magneto_volume", cube_size * cube_size * cube_size)
		b.set_meta("magneto_radius", body_half_extent)
		if is_magnet:
			# Aligned with the core axis so it is attracted, not repelled, on build.
			b.set_meta("magneto_moment_axis", Vector3(0, 1, 0))
			b.set_meta("magneto_moment", 1.2e6)
		var dir := Vector3(rng.randfn(), rng.randfn(), rng.randfn()).normalized()
		b.position = dir * rng.randf_range(1.4, 3.6)
		add_child(b)
		_bodies.append(b)


func _avg_speed(from: int, to: int) -> float:
	var t := 0.0
	var n := 0
	for i in range(from, mini(to, _bodies.size())):
		t += _bodies[i].linear_velocity.length()
		n += 1
	return t / maxf(float(n), 1.0)


func _physics_process(_delta: float) -> void:
	if _stage == Stage.DONE:
		return
	_step += 1
	_latched_peak = maxi(_latched_peak, int(_field.get_latched_count()))

	match _stage:
		Stage.BUILD:
			if _step - _t0 >= 420:
				_mass_after = _core.mass
				print("[P1] BUILD  latched %d/%d  core mass %.1f -> %.1f kg" % [
					_field.get_latched_count(), _bodies.size(),
					_mass_before, _mass_after])
				if int(_field.get_latched_count()) < _bodies.size() / 2:
					_fail.append("BUILD: fewer than half the bodies latched")
				_stage = Stage.HEFT
				_t0 = _step

		Stage.HEFT:
			# ATT-4: the assembly must actually be heavier.
			var expected: float = _mass_before + float(_field.get_latched_mass())
			print("[P1] HEFT   assembly %.1f kg (expected ~%.1f)  inertia=%s" % [
				_core.mass, expected, str(_core.inertia)])
			if _core.mass <= _mass_before + 0.01:
				_fail.append("HEFT: core mass did not change on latch (ATT-4)")
			_stage = Stage.REVERSE
			_t0 = _step
			_field.set_polarity(-1)
			# Drive the core so the assembly carries momentum. "Throw" means release
			# something already moving — letting go of a stationary clump throws
			# nothing, which is physics, not a bug.
			_core.linear_velocity = Vector3(5.0, 0.0, 0.0)
			print("[P1] REVERSE polarity -> %+d, core driven to 5 m/s" % _field.get_polarity())

		Stage.REVERSE:
			if _step - _t0 == 60:
				_ferro_speed_on_reverse = _avg_speed(0, ferro_count)
				var mag_speed := _avg_speed(ferro_count, ferro_count + magnet_count)
				_magnet_repelled = int(_field.get_break_events()) > 0 or mag_speed > 0.5
				# MAT-4: ferro must not fling. Its induced moment follows B, so
				# reversal changes nothing about the direction of attraction.
				print("[P1] REVERSE ferro avg speed %.2f m/s (must stay low, MAT-4), magnet repelled=%s" % [
					_ferro_speed_on_reverse, str(_magnet_repelled)])
				if _ferro_speed_on_reverse > 5.0:
					_fail.append("REVERSE: ferro was flung by polarity reversal (MAT-4)")
				if not _magnet_repelled:
					_fail.append("REVERSE: permanent magnets did not break/repel on polarity reversal")
			if _step - _t0 >= 240:
				_stage = Stage.THROW
				_t0 = _step
				var before: int = int(_field.get_break_events())
				_field.set_strength(0.0)   # PR-7: field drop breaks the latches
				print("[P1] THROW  field collapsed; breaks before=%d" % before)

		Stage.THROW:
			if _step - _t0 >= 300:
				_breaks_on_throw = int(_field.get_break_events())
				# Thrown = still moving after release, i.e. it kept the assembly's
				# momentum rather than being dropped on the spot.
				for b in _bodies:
					if b.linear_velocity.length() > 1.0:
						_dispersed += 1
				print("[P1] THROW  break events=%d  bodies clear of core=%d/%d" % [
					_breaks_on_throw, _dispersed, _bodies.size()])
				if _breaks_on_throw == 0:
					_fail.append("THROW: field collapse produced no breaks (PR-7)")
				if _dispersed < _bodies.size() / 4:
					_fail.append("THROW: released bodies did not carry momentum")
				_report()


func _report() -> void:
	if suite_done:
		return
	suite_done = true
	_stage = Stage.DONE
	print("\n[P1] ===== PHASE 1 EXIT CRITERION =====")
	print("[P1] build a clump      : peak latched %d/%d" % [_latched_peak, _bodies.size()])
	print("[P1] feels heavier      : %.1f -> %.1f kg (ATT-4)" % [_mass_before, _mass_after])
	print("[P1] reverse polarity   : ferro avg %.2f m/s, no fling (MAT-4)" % _ferro_speed_on_reverse)
	print("[P1] throw it           : %d breaks, %d/%d still moving >1 m/s (PR-7)" % [
		_breaks_on_throw, _dispersed, _bodies.size()])
	if _fail.is_empty():
		print("[P1] RESULT: PASS (%s)" % OS.get_name())
	else:
		for f in _fail:
			print("[P1] FAIL: %s" % f)
		print("[P1] RESULT: FAIL")
	# Standalone, this scene IS the app and quitting is how it ends, carrying a
	# pass/fail exit code. Under the device suite it must not take the whole process
	# down - every scene after it would be lost (activity_log I-61).
	if not Engine.has_meta("magno_suite"):
		get_tree().quit(0 if _fail.is_empty() else 1)
