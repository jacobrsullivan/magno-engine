# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
extends Node3D
## 0c.1 / 0c.2 — INTEGRATION TEST.
##
## 0c.1 asserts the force actually handed to the solver equals MagnetoStep()'s output,
## for every body, every tick — the evaluation/application split (D-1) is only sound
## if nothing is lost or mangled between the two halves.
##
## 0c.2 A/Bs the two application paths (server-direct vs node callbacks) at 64 bodies
## and reports one number, per implementation-plan.md 0c.2.

@export var body_count: int = 64
@export var warmup_steps: int = 30
@export var measure_steps: int = 600

enum Stage { WARMUP, VERIFY, AB_SERVER, AB_NODE, DONE }

var _field: Node3D
var _stage: int = Stage.WARMUP
var _step: int = 0
var _mismatches: int = 0
var _checked: int = 0
var _worst_delta: float = 0.0
var _eval_us: Array[float] = []
var _apply_server_us: Array[float] = []
var _apply_node_us: Array[float] = []
var _saw_suppressed: int = 0
var _saw_clamped: int = 0
var _max_seen_bodies: int = 0


## Set true by this scene's own report, and read by the device-suite runner. A scene
## that never sets it was cut short by its wall-clock budget, and MUST NOT be read as
## a pass (activity_log I-61).
var suite_done: bool = false


func _ready() -> void:
	_field = $MagnetoField
	if _field == null:
		push_error("[0c] MagnetoField node missing — did the extension load?")
		# Standalone, this scene IS the app and quitting is how it ends, carrying a
		# pass/fail exit code. Under the device suite it must not take the whole process
		# down - every scene after it would be lost (activity_log I-61).
		if not Engine.has_meta("magno_suite"):
			get_tree().quit(1)
		return
	print("[0c] engine=%s  physics_engine=%s" % [
		Engine.get_version_info().string,
		ProjectSettings.get_setting("physics/3d/physics_engine")])
	print("[0c] MagnetoField class loaded OK; spawning %d ferro bodies" % body_count)
	_spawn_bodies()


func _spawn_bodies() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 20260823
	for i in body_count:
		var b := RigidBody3D.new()
		b.mass = 2.0
		b.can_sleep = false          # PERF-13
		b.continuous_cd = true       # PARAM-3a / FS-4b — load-bearing
		var cs := CollisionShape3D.new()
		var box := BoxShape3D.new()
		box.size = Vector3.ONE * 0.3
		cs.shape = box
		b.add_child(cs)
		# Material class + geometry ride on node meta so authoring stays in the scene.
		b.set_meta("magneto_material", 1)   # Ferro
		b.set_meta("magneto_volume", 0.027)
		b.set_meta("magneto_radius", 0.15)
		b.contact_monitor = true
		b.max_contacts_reported = 4
		# Spread across the live band, biased outward so most bodies get real force.
		var dir := Vector3(rng.randfn(), rng.randfn(), rng.randfn()).normalized()
		var r: float = rng.randf_range(0.8, 3.9)
		b.position = dir * r
		add_child(b)


func _physics_process(_delta: float) -> void:
	_step += 1
	var n: int = _field.get_body_count()
	_max_seen_bodies = maxi(_max_seen_bodies, n)

	match _stage:
		Stage.WARMUP:
			if _step >= warmup_steps:
				print("[0c] warmup done; %d bodies in field radius" % n)
				_stage = Stage.VERIFY
				_step = 0

		Stage.VERIFY:
			# 0c.1: applied force must equal MagnetoStep output, exactly.
			for i in n:
				var applied: Vector3 = _field.get_applied_force(i)
				var stepped: Vector3 = _field.get_step_force(i)
				var d: float = (applied - stepped).length()
				_worst_delta = maxf(_worst_delta, d)
				_checked += 1
				if d > 1e-6:
					_mismatches += 1
			_saw_suppressed = maxi(_saw_suppressed, _field.get_suppressed_count())
			_saw_clamped = maxi(_saw_clamped, _field.get_clamped_count())
			if _step >= 120:
				print("[0c.1] applied-vs-step: %d checks, %d mismatches, worst delta %.12f N" % [
					_checked, _mismatches, _worst_delta])
				print("[0c.1] peak suppressed=%d  peak clamped=%d  bodies=%d" % [
					_saw_suppressed, _saw_clamped, _max_seen_bodies])
				print("[0c.1] %s" % ["PASS" if _mismatches == 0 else "FAIL"])
				_stage = Stage.AB_SERVER
				_step = 0
				_field.set_apply_path(0)  # ServerDirect

		Stage.AB_SERVER:
			_eval_us.append(_field.get_last_eval_usec())
			_apply_server_us.append(_field.get_last_apply_usec())
			if _step >= measure_steps:
				_stage = Stage.AB_NODE
				_step = 0
				_field.set_apply_path(1)  # NodeCallback

		Stage.AB_NODE:
			_apply_node_us.append(_field.get_last_apply_usec())
			if _step >= measure_steps:
				_report_ab()
				_stage = Stage.DONE
				# Standalone, this scene IS the app and quitting is how it ends, carrying a
				# pass/fail exit code. Under the device suite it must not take the whole process
				# down - every scene after it would be lost (activity_log I-61).
				if not Engine.has_meta("magno_suite"):
					get_tree().quit(0 if _mismatches == 0 else 1)


func _pct(a: Array[float], q: float) -> float:
	if a.is_empty():
		return 0.0
	var s := a.duplicate()
	s.sort()
	return s[mini(int(s.size() * q), s.size() - 1)]


func _report_ab() -> void:
	if suite_done:
		return
	suite_done = true
	print("[0c.2] --- application path A/B at %d bodies ---" % _max_seen_bodies)
	print("[0c.2] evaluation      p50 %7.1f us | p95 %7.1f us" % [
		_pct(_eval_us, 0.50), _pct(_eval_us, 0.95)])
	print("[0c.2] apply server    p50 %7.1f us | p95 %7.1f us" % [
		_pct(_apply_server_us, 0.50), _pct(_apply_server_us, 0.95)])
	print("[0c.2] apply node      p50 %7.1f us | p95 %7.1f us" % [
		_pct(_apply_node_us, 0.50), _pct(_apply_node_us, 0.95)])
	var s: float = _pct(_apply_server_us, 0.50)
	var nd: float = _pct(_apply_node_us, 0.50)
	if s <= nd:
		print("[0c.2] RESULT: server-direct is faster (%.2fx). Keep it (D-1)." % [
			nd / maxf(s, 0.001)])
	else:
		print("[0c.2] RESULT: node callbacks are faster (%.2fx)." % [s / maxf(nd, 0.001)])
		print("[0c.2] Per D-1 this is a cheap swap — the pure-function boundary holds.")
	var total: float = _pct(_eval_us, 0.95) + _pct(_apply_server_us, 0.95)
	print("[0c.2] MagnetoForce total p95 = %.1f us against a 1000 us budget (%s)" % [
		total, "WITHIN" if total <= 1000.0 else "OVER"])
