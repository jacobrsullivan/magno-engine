# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
extends Node3D
## PHASE 2 EXIT CRITERION — "three modules that play differently: iron plate,
## copper ring, bar magnet."
##
## Each module is dropped into the same field from the same distance, and the test
## asserts that each behaves in its OWN documented way rather than merely existing:
##
##   iron plate (ferro)      — pulled in hard, latches, no alignment torque (MAT-4c)
##   copper ring (conductive)— NOT attracted at all; only resists crossing field lines,
##                             so it must arrive far slower or not at all (MAT-5)
##   bar magnet (perm.)      — attracts or REPELS by orientation, and aligns (MAT-6)
##
## Also exercises the emitter budget (PR-9, FS-13/14): more emitter-capable modules are
## latched than the cap allows, and the overflow must be reported, not silent.

const MAT_FERRO := 1
const MAT_MAGNET := 2
const MAT_CONDUCTIVE := 3

var _field: Node3D
var _plate: RigidBody3D
var _ring: RigidBody3D
var _magnet_aligned: RigidBody3D
var _magnet_opposed: RigidBody3D
var _emitter_modules: Array[RigidBody3D] = []

var _step: int = 0
var _fail: Array[String] = []
var _plate_travel: float = 0.0
var _ring_travel: float = 0.0
var _aligned_travel: float = 0.0
var _opposed_travel: float = 0.0
var _start: Dictionary = {}


## Set true by this scene's own report, and read by the device-suite runner. A scene
## that never sets it was cut short by its wall-clock budget, and MUST NOT be read as
## a pass (activity_log I-61).
var suite_done: bool = false


func _make(mat: int, size: Vector3, mass: float, pos: Vector3, name_: String) -> RigidBody3D:
	var b := RigidBody3D.new()
	b.name = name_
	b.mass = mass
	b.gravity_scale = 0.0
	b.can_sleep = false
	b.continuous_cd = true
	b.contact_monitor = true
	b.max_contacts_reported = 8
	var cs := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = size
	cs.shape = box
	b.add_child(cs)
	b.set_meta("magneto_material", mat)
	b.set_meta("magneto_volume", size.x * size.y * size.z)
	b.set_meta("magneto_radius", minf(minf(size.x, size.y), size.z) * 0.5)
	b.position = pos
	add_child(b)
	_start[b] = pos
	return b


func _ready() -> void:
	_field = $MagnetoField
	_field.set_strength(1.0)
	_field.set_polarity(1)

	# The three modules, all released from the same radius so the comparison is fair.
	_plate = _make(MAT_FERRO, Vector3(0.6, 0.6, 0.3), 4.0, Vector3(2.6, 0, 0), "IronPlate")
	_ring = _make(MAT_CONDUCTIVE, Vector3(0.5, 0.5, 0.3), 2.5, Vector3(0, 2.6, 0), "CopperRing")
	_magnet_aligned = _make(MAT_MAGNET, Vector3(0.3, 0.3, 0.9), 3.0, Vector3(0, 0, 2.6), "BarMagnetN")
	_magnet_opposed = _make(MAT_MAGNET, Vector3(0.3, 0.3, 0.9), 3.0, Vector3(0, 0, -2.6), "BarMagnetS")

	# NOTE: "aligned" means aligned with B *at the body's position*, which is NOT the
	# same as aligned with the core's axis. A dipole's field reverses between its polar
	# and equatorial regions: on the +Y axis B runs along +Y, but out on the equator
	# (where these two sit, on +/-Z) B runs along -Y. Assuming otherwise inverted this
	# test on the first run — the engine was right and the test was wrong.
	_magnet_aligned.set_meta("magneto_moment_axis", Vector3(0, -1, 0))
	_magnet_aligned.set_meta("magneto_moment", 1.2e6)
	# Same magnet, moment reversed — must be pushed away, which ferro can never be.
	_magnet_opposed.set_meta("magneto_moment_axis", Vector3(0, 1, 0))
	_magnet_opposed.set_meta("magneto_moment", 1.2e6)

	# PR-9: more emitter-capable modules than the cap of 8, to force overflow.
	for i in 11:
		var m := _make(MAT_FERRO, Vector3(0.3, 0.3, 0.3), 2.0,
			Vector3(cos(i * 0.57) * 1.15, sin(i * 0.57) * 1.15, 0.35), "Module%d" % i)
		m.set_meta("magneto_emitter", 0.25)
		m.set_meta("magneto_emitter_axis", Vector3(0, 1, 0))
		_emitter_modules.append(m)

	print("[P2] three modules + %d emitter-capable modules, emitter cap = 8" %
		_emitter_modules.size())


func _travel(b: RigidBody3D) -> float:
	return float(_start[b].length() - b.global_position.length())


func _physics_process(_delta: float) -> void:
	_step += 1
	if _step != 600:
		return
	suite_done = true

	_plate_travel = _travel(_plate)
	_ring_travel = _travel(_ring)
	_aligned_travel = _travel(_magnet_aligned)
	_opposed_travel = _travel(_magnet_opposed)

	print("\n[P2] ===== PHASE 2 EXIT CRITERION =====")
	print("[P2] after 10 s, distance travelled toward the core:")
	print("[P2]   iron plate  (ferro)      %+6.2f m   latched=%s" % [
		_plate_travel, str(_plate.freeze)])
	print("[P2]   copper ring (conductive) %+6.2f m" % _ring_travel)
	print("[P2]   bar magnet  (aligned)    %+6.2f m" % _aligned_travel)
	print("[P2]   bar magnet  (opposed)    %+6.2f m" % _opposed_travel)

	# 1. Ferro is drawn in hard.
	if _plate_travel < 1.0:
		_fail.append("iron plate barely moved (%.2f m) — ferro should be pulled in" % _plate_travel)
	# 2. Conductive is NOT attracted. It has no attraction term at all, so it should
	#    travel far less than the plate. This is the module's whole character.
	if _ring_travel > _plate_travel * 0.5:
		_fail.append("copper ring travelled %.2f m vs plate %.2f m — conductive must not be attracted" % [
			_ring_travel, _plate_travel])
	# 3. Permanent magnets: orientation decides attract vs repel. Ferro cannot do this.
	if _aligned_travel <= 0.0:
		_fail.append("aligned bar magnet was not attracted (%.2f m)" % _aligned_travel)
	if _opposed_travel >= 0.0:
		_fail.append("opposed bar magnet was not repelled (%.2f m)" % _opposed_travel)
	# 4. The three must be genuinely DIFFERENT, not three skins on one behaviour.
	var spread: float = maxf(maxf(_plate_travel, _ring_travel), _aligned_travel) \
		- minf(minf(_plate_travel, _ring_travel), _opposed_travel)
	if spread < 1.0:
		_fail.append("modules behave too similarly (spread %.2f m)" % spread)

	# 5. PR-9 / FS-13 / FS-14 — the budget is enforced and the overflow is visible.
	var active: int = int(_field.get_emitters_active())
	var culled: int = int(_field.get_emitters_culled())
	print("[P2] emitter budget: active=%d culled=%d (cap 8, %d modules tagged)" % [
		active, culled, _emitter_modules.size()])
	if active > 8:
		_fail.append("emitter cap breached: %d active" % active)
	if active + culled > 0 and culled == 0 and active == 8:
		_fail.append("overflow not reported despite being at the cap (FS-14)")

	print("[P2] latched=%d  core mass=%.1f kg" % [
		int(_field.get_latched_count()), ($Core as RigidBody3D).mass])

	if _fail.is_empty():
		print("[P2] RESULT: PASS (%s)" % OS.get_name())
	else:
		for f in _fail:
			print("[P2] FAIL: %s" % f)
		print("[P2] RESULT: FAIL")
	# Standalone, this scene IS the app and quitting is how it ends, carrying a
	# pass/fail exit code. Under the device suite it must not take the whole process
	# down - every scene after it would be lost (activity_log I-61).
	if not Engine.has_meta("magno_suite"):
		get_tree().quit(0 if _fail.is_empty() else 1)
