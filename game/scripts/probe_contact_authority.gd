# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
extends Node3D
## 0a.2 — CONTACT-AUTHORITY PROBE (spike).
##
## Measures the force at which the contact solver stops holding two bodies apart.
## That number is the real ceiling FS-4 clamps against; parameters.md ships a DERIVED
## value (F_max = 72 N) that FS-4a requires replacing with this measurement.
##
## Method: rest a body on a static floor, then hold a CONSTANT force for a fixed
## number of steps and record steady-state penetration. Exponential search for a force
## that breaches slop, then bisect. Steady state is the right thing to measure — a
## continuous ramp conflates solver stiffness with transient response, and takes
## minutes of wall time to reach useful magnitudes.
##
## Output: one number. Record it in docs/subsystems/parameters.md and re-run the
## headless soak (magnetoforce/tests/test_soak.cpp) against it.

@export var body_mass: float = 2.0          ## kg, reference cube (parameters.md §2)
@export var slop_threshold: float = 0.01    ## m, d_slop assumed by PARAM-3
@export var settle_steps: int = 90
@export var hold_steps: int = 24            ## steps held at each candidate force
@export var bisect_iterations: int = 20
@export var force_cap: float = 1.0e7        ## runaway guard

enum Phase { SETTLE, SEARCH, BISECT, TUNNEL, DONE }

var _body: RigidBody3D
var _phase: int = Phase.SETTLE
var _rest_y: float = 0.0
var _step: int = 0
var _trial_force: float = 8.0
var _lo: float = 0.0                        ## known-safe force
var _hi: float = 0.0                        ## known-breaching force
var _iter: int = 0
var _worst_pen: float = 0.0
var _derived_f_max: float = 72.0


func _ready() -> void:
	_body = $Cube as RigidBody3D
	_body.mass = body_mass
	print("[0a.2] contact-authority probe starting")
	print("[0a.2] engine=%s  physics_engine=%s  tick=%d Hz" % [
		Engine.get_version_info().string,
		ProjectSettings.get_setting("physics/3d/physics_engine"),
		Engine.physics_ticks_per_second])
	print("[0a.2] mass=%.2f kg  slop=%.4f m  hold=%d steps  CCD=%s" % [
		body_mass, slop_threshold, hold_steps, str(_body.continuous_cd)])


func _reset_body() -> void:
	_body.linear_velocity = Vector3.ZERO
	_body.angular_velocity = Vector3.ZERO
	_body.global_position = Vector3(0.0, _rest_y, 0.0)
	_worst_pen = 0.0
	_step = 0


func _physics_process(_delta: float) -> void:
	if _phase == Phase.DONE:
		return
	_step += 1

	if _phase == Phase.TUNNEL:
		_body.apply_central_force(Vector3(0.0, -_trial_force, 0.0))
		# Thin floor sits at y = 1.0, 0.02 m thick. Below 0.9 means it went through.
		if _body.global_position.y < 0.9:
			print("[0a.2]   TUNNELLED at %.0f N (speed %.1f m/s, y=%.3f)" % [
				_trial_force, _body.linear_velocity.length(),
				_body.global_position.y])
			print("[0a.2]   RESULT: tunnelling threshold ~%.0f N" % _trial_force)
			_phase = Phase.DONE
			# Standalone, this scene IS the app and quitting is how it ends, carrying a
			# pass/fail exit code. Under the device suite it must not take the whole process
			# down - every scene after it would be lost (activity_log I-61).
			if not Engine.has_meta("magno_suite"):
				get_tree().quit(0)
			return
		if _step >= hold_steps * 3:
			print("[0a.2]   held %10.1f N -> no tunnel (speed %.1f m/s)" % [
				_trial_force, _body.linear_velocity.length()])
			_trial_force *= 4.0
			_body.global_position = Vector3(0.0, 3.0, 0.0)
			_body.linear_velocity = Vector3.ZERO
			_step = 0
			if _trial_force > force_cap:
				print("[0a.2]   RESULT: no tunnelling up to %.0f N either." % force_cap)
				print("[0a.2]   CCD is holding. R-1's failure mode is not penetration.")
				_phase = Phase.DONE
				# Standalone, this scene IS the app and quitting is how it ends, carrying a
				# pass/fail exit code. Under the device suite it must not take the whole process
				# down - every scene after it would be lost (activity_log I-61).
				if not Engine.has_meta("magno_suite"):
					get_tree().quit(0)
		return

	if _phase == Phase.SETTLE:
		if _step >= settle_steps:
			_rest_y = _body.global_position.y
			print("[0a.2] settled at y=%.6f" % _rest_y)
			_phase = Phase.SEARCH
			_reset_body()
		return

	# Hold the candidate force and track the worst penetration seen.
	_body.apply_central_force(Vector3(0.0, -_trial_force, 0.0))
	var pen: float = _rest_y - _body.global_position.y
	_worst_pen = maxf(_worst_pen, pen)
	if _step < hold_steps:
		return

	var breached: bool = _worst_pen > slop_threshold

	if _phase == Phase.SEARCH:
		print("[0a.2]   trial %10.1f N -> penetration %.5f m%s" % [
			_trial_force, _worst_pen, "  BREACH" if breached else ""])
		if breached:
			_hi = _trial_force
			_phase = Phase.BISECT
			_iter = 0
		else:
			_lo = _trial_force
			_trial_force *= 2.0
			if _trial_force > force_cap:
				_finish_abort()
				return
		_reset_body()
		return

	# BISECT
	if breached:
		_hi = _trial_force
	else:
		_lo = _trial_force
	_iter += 1
	if _iter >= bisect_iterations:
		_finish(_lo, _hi)
		return
	_trial_force = 0.5 * (_lo + _hi)
	_reset_body()


## No steady force up to the cap breached slop. That is a RESULT, not a failure: it
## says steady-state penetration is not the binding constraint. Move on to the failure
## mode PR-1 actually names — tunnelling through a thin collider.
func _finish_abort() -> void:
	print("[0a.2] RESULT: no slop breach up to %.0f N (%.0f x the derived F_max)." % [
		force_cap, force_cap / _derived_f_max])
	print("[0a.2]   Steady-state penetration is NOT the binding constraint.")
	print("[0a.2]   PARAM-3 derives F_max from contact slop; that premise is falsified.")
	print("[0a.2] --- second probe: tunnelling through a thin collider (PR-1) ---")
	_phase = Phase.TUNNEL
	_trial_force = 100.0
	var thin := $ThinFloor as StaticBody3D
	thin.visible = true
	($ThinFloor/CollisionShape3D as CollisionShape3D).disabled = false
	($Floor/CollisionShape3D as CollisionShape3D).disabled = true
	_body.global_position = Vector3(0.0, 3.0, 0.0)
	_body.linear_velocity = Vector3.ZERO
	_step = 0


func _finish(lo: float, hi: float) -> void:
	_phase = Phase.DONE
	print("[0a.2] RESULT: contact authority = %.1f N  (bracket %.1f .. %.1f N)" % [
		lo, lo, hi])
	print("[0a.2]   that is %.1f x the derived F_max of %.1f N" % [
		lo / _derived_f_max, _derived_f_max])
	if lo < _derived_f_max:
		print("[0a.2]   *** MEASURED CEILING IS BELOW THE DERIVED CLAMP ***")
		print("[0a.2]   Per implementation-plan.md section 4: lower F_max to this value;")
		print("[0a.2]   m_sat follows automatically (PARAM-4). Re-run fit_params.")
	else:
		print("[0a.2]   derived clamp of %.1f N is SAFE (headroom %.1f x)" % [
			_derived_f_max, lo / _derived_f_max])
	# Standalone, this scene IS the app and quitting is how it ends, carrying a
	# pass/fail exit code. Under the device suite it must not take the whole process
	# down - every scene after it would be lost (activity_log I-61).
	if not Engine.has_meta("magno_suite"):
		get_tree().quit(0)
