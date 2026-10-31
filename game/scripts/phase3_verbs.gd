# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
extends Node3D
## PHASE 3 — "pulse and AC modes for the throw and spin-up verbs" (PR-13, FS-16/17).
##
## Both verbs are only modulation of m(t); there is no Maxwell solve anywhere. This
## checks each one does something the DC field cannot:
##
##   THROW    — a pulse spikes the moment, so a body already latched is flung harder
##              than steady DC ever would. One shot, then decay.
##   SPIN-UP  — AC reverses the field several times a second, so a permanent magnet is
##              driven back and forth instead of settling. Frequency is clamped below
##              the tick rate so it cannot alias (FS-17).

const MAT_FERRO := 1
const MAT_MAGNET := 2

enum Stage { DC_BASELINE, PULSE, AC_SETTLE, AC_MEASURE, DONE }

var _field: Node3D
var _ferro: RigidBody3D
var _magnet: RigidBody3D
var _stage: int = Stage.DC_BASELINE
var _step: int = 0
var _t0: int = 0
var _fail: Array[String] = []

var _dc_moment: float = 0.0
var _pulse_peak: float = 0.0
var _pulse_late: float = 0.0
var _ac_reversals: int = 0
var _ac_prev_sign: int = 0
var _magnet_reversals: int = 0
var _magnet_prev_vsign: int = 0


## Velocity along the line from the core, signed: positive is outward.
## Set true by this scene's own report, and read by the device-suite runner. A scene
## that never sets it was cut short by its wall-clock budget, and MUST NOT be read as
## a pass (activity_log I-61).
var suite_done: bool = false


func _radial_speed() -> float:
	var d := _magnet.global_position
	if d.length() < 1e-6:
		return 0.0
	return _magnet.linear_velocity.dot(d.normalized())


func _make(mat: int, pos: Vector3, name_: String) -> RigidBody3D:
	var b := RigidBody3D.new()
	b.name = name_
	b.mass = 2.0
	b.gravity_scale = 0.0
	b.can_sleep = false
	b.continuous_cd = true
	b.contact_monitor = true
	b.max_contacts_reported = 8
	var cs := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = Vector3.ONE * 0.3
	cs.shape = box
	b.add_child(cs)
	b.set_meta("magneto_material", mat)
	b.set_meta("magneto_volume", 0.027)
	b.set_meta("magneto_radius", 0.15)
	b.position = pos
	add_child(b)
	return b


func _ready() -> void:
	_field = $MagnetoField
	_field.set_strength(1.0)
	_field.set_polarity(1)
	_field.set_mode(0)                      # DC
	# Latching OFF for this scene. Not a workaround — a real interaction: ATT-2
	# suppresses all field force once a constraint owns a body, so AC can only drive
	# FREE bodies. "Spin-up" is a verb for things you have not caught yet. The first
	# run of this test read as "AC does nothing" purely because the magnet had latched
	# during the DC phase.
	_field.set_latching_enabled(false)
	_ferro = _make(MAT_FERRO, Vector3(1.4, 0, 0), "Ferro")
	_magnet = _make(MAT_MAGNET, Vector3(0, 0, 1.6), "BarMagnet")
	_magnet.set_meta("magneto_moment_axis", Vector3(0, -1, 0))
	_magnet.set_meta("magneto_moment", 1.2e6)
	# Damping so the magnet OSCILLATES in place under AC rather than integrating away
	# out of the field. Without it the body simply escapes and the verb is unmeasurable.
	_magnet.linear_damp = 4.0
	print("[P3] DC baseline -> pulse (throw) -> AC (spin-up), ac cap %.1f Hz" %
		float(_field.get_ac_freq()))


func _physics_process(_delta: float) -> void:
	if _stage == Stage.DONE:
		return
	_step += 1
	var mm: float = float(_field.get_modulated_moment())

	match _stage:
		Stage.DC_BASELINE:
			if _step - _t0 >= 60:
				_dc_moment = absf(mm)
				print("[P3] DC     moment %.1f" % _dc_moment)
				_field.trigger_pulse()
				_stage = Stage.PULSE
				_t0 = _step

		Stage.PULSE:
			_pulse_peak = maxf(_pulse_peak, absf(mm))
			if _step - _t0 >= 60:
				_pulse_late = absf(mm)
				print("[P3] PULSE  peak %.1f (%.2fx DC), settled back to %.1f" % [
					_pulse_peak, _pulse_peak / maxf(_dc_moment, 1e-9), _pulse_late])
				if _pulse_peak <= _dc_moment * 1.5:
					_fail.append("pulse did not spike above DC (%.1f vs %.1f)" % [
						_pulse_peak, _dc_moment])
				if _pulse_late > _dc_moment * 1.1:
					_fail.append("pulse did not decay back (%.1f)" % _pulse_late)
				_field.set_mode(2)          # AC
				_field.set_ac_freq(4.0)
				_stage = Stage.AC_SETTLE
				_t0 = _step

		Stage.AC_SETTLE:
			if _step - _t0 >= 60:
				_stage = Stage.AC_MEASURE
				_t0 = _step
				_ac_prev_sign = signi(int(signf(mm)))
				_magnet_prev_vsign = signi(int(signf(_radial_speed())))

		Stage.AC_MEASURE:
			var sgn: int = signi(int(signf(mm)))
			if sgn != 0 and _ac_prev_sign != 0 and sgn != _ac_prev_sign:
				_ac_reversals += 1
			if sgn != 0:
				_ac_prev_sign = sgn
			# The magnet should be driven back and forth, not settle.
			# The force on an equatorial body is RADIAL, not along the core axis —
			# measuring the wrong component read as "not driven" on the first run.
			var vs: int = signi(int(signf(_radial_speed())))
			if vs != 0 and _magnet_prev_vsign != 0 and vs != _magnet_prev_vsign:
				_magnet_reversals += 1
			if vs != 0:
				_magnet_prev_vsign = vs
			# NOTE if you re-add sampling here: do NOT sample at a multiple of the AC
			# period (15 steps at 4 Hz). Every sample lands on a zero crossing and the
			# moment reads 0 throughout, which looks like the mode is dead.
			if _step - _t0 >= 120:          # 2 seconds at 4 Hz -> ~16 field reversals
				_report()


func _report() -> void:
	if suite_done:
		return
	suite_done = true
	_stage = Stage.DONE
	print("[P3] AC     field reversals in 2 s at 4 Hz: %d (expect ~16)" % _ac_reversals)
	print("[P3] AC     magnet velocity reversals: %d (driven, not settled)" %
		_magnet_reversals)
	if _ac_reversals < 12 or _ac_reversals > 20:
		_fail.append("AC reversal count %d is not ~16 — check FS-17 clamping" %
			_ac_reversals)
	if _magnet_reversals < 2:
		_fail.append("AC did not drive the magnet back and forth (%d reversals)" %
			_magnet_reversals)

	print("\n[P3] ===== PHASE 3 VERBS =====")
	print("[P3] throw   (pulse): peak %.2fx DC, decays back" % [
		_pulse_peak / maxf(_dc_moment, 1e-9)])
	print("[P3] spin-up (AC)   : %d field reversals, magnet driven %d times" % [
		_ac_reversals, _magnet_reversals])
	if _fail.is_empty():
		print("[P3] RESULT: PASS (%s)" % OS.get_name())
	else:
		for f in _fail:
			print("[P3] FAIL: %s" % f)
		print("[P3] RESULT: FAIL")
	# Standalone, this scene IS the app and quitting is how it ends, carrying a
	# pass/fail exit code. Under the device suite it must not take the whole process
	# down - every scene after it would be lost (activity_log I-61).
	if not Engine.has_meta("magno_suite"):
		get_tree().quit(0 if _fail.is_empty() else 1)
