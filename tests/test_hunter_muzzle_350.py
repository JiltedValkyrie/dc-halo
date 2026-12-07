"""#350: Hunters fired from their faces. The Hunter's weapon (weapons\\fuel rod gun\\hunter fuel rod) has no model and no hand marker (an integrated weapon), so
capture_held never captured a muzzle and gameplay fired from the eye. OpenCE weapons.c:1897-1908 weapon_get_effect_object_index: an invisible weapon's effect
object is its parent, and trigger_create_projectiles (:2452) starts the shot at that object's `primary trigger` marker: the Hunter biped's, on its right
forearm (the cannon). level.c body_muzzle_capture hands that marker to gameplay_set_actor_muzzle; the fuel rod shot and the charge glow both read it."""
import os
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


def body(text, head):
    at = text[text.index(head):]
    return at[:at.index("\n}\n")]


class HunterMuzzle(unittest.TestCase):
    def test_the_body_marker_is_the_muzzle(self):
        lv = read("src/level.c")
        f = body(lv, "static void body_muzzle_capture(model_t *m, const placement_t *pl, const anim_mat_t *skin, int actor, unsigned weapon_kind) {")
        self.assertIn('model_marker(m, "primary trigger", 0, &node, &marker) && node < ANIM_MAX_NODES', f)
        self.assertIn("anim_mat_mul(&bind, &marker, &m->trig_local);", f)
        self.assertIn("if (skin) anim_mat_mul(&skin[m->trig_node], &m->trig_local, &local);", f)
        self.assertIn("anim_mat_mul(&place, &local, &world);", f)
        self.assertIn("gameplay_set_actor_muzzle(&gameplay, actor, world.elem + 9, weapon_kind);", f)

    def test_only_an_integrated_weapon_takes_it(self):
        held = body(read("src/level.c"), "static void capture_held(const model_t *m, const placement_t *pl, const anim_mat_t *skin) {")
        gate = held.index("if (w == -2 && a->state != GP_DEAD && a->weapon == GP_WEAPON_UNKNOWN && a->vlink == GP_VLINK_LINKED && !(a->ai_flags & GP_AI_SEATED)) {")
        self.assertLess(gate, held.index("if (w == -2 || a->state == GP_DEAD || held_count >= GP_MAX_ACTORS) return;"))
        self.assertIn("if (v && !v->hand_marker[0] && skin) body_muzzle_capture((model_t *)m, pl, skin, pl->actor, a->weapon);", held)   # #518: never the bind pose
        self.assertIn("static void actor_muzzle_refresh(int slot) {", read("src/level.c"))   # #518: a stale muzzle is posed from the gameplay animator
        self.assertIn("pose_actor(m, &a->anim, actor_fire[slot].id == a->id ? &actor_fire[slot] : NULL, a, skin);\n    body_muzzle_capture(m, pl, skin, slot, a->weapon);", read("src/level.c"))
        self.assertIn("gameplay_muzzle_refresh = actor_muzzle_refresh;", read("src/level.c"))
        self.assertIn("gameplay_muzzle_refresh(slot);", read("src/gameplay.c"))
        self.assertIn("actor_muzzle_refresh(i);   /* #518", read("src/level.c"))   # the charge glow

    def test_the_shot_and_the_glow_read_the_captured_muzzle(self):
        gp = read("src/gameplay.c")
        self.assertIn("if (at_muzzle) memcpy(muzzle, g->actor_muzzle[slot], sizeof(muzzle));", gp)
        self.assertIn("memcpy(m, gameplay.actor_muzzle[i], sizeof(m));", body(read("src/level.c"), "static void draw_hunter_charge_glow(void) {"))

    def test_the_node_rides_in_the_padding(self):
        lv = read("src/level.c")
        self.assertRegex(lv, r"uint8_t trig_state;[^\n]*\n\s*uint8_t trig_node;[^\n]*\n\s*anim_mat_t trig_local;")


def _real_iso():
    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    try:
        import halotags as ht
        image = ht.config().get("HALO_XISO")
    except Exception:
        return None
    return ht if image and os.path.isfile(image) else None


@unittest.skipUnless(_real_iso(), "needs the Halo disc image (HALO_XISO)")
class HunterTagData(unittest.TestCase):
    """The tag facts the fix rests on (b30, the Hunters' map): the weapon has no model, the biped's primary trigger is on the right forearm, away from the head."""

    def test_b30_hunter(self):
        ht = _real_iso()
        m = ht.load_map("b30")
        weap = m.find("weap", "hunter fuel rod")[0]
        self.assertIsNone(weap.node["model"] or None)
        bipd = [t for t in m.find("bipd", "hunter") if t.path.endswith("hunter")][0]
        mod = bipd.node["model"].tag.node
        nodes = mod["nodes"]
        trig = [mk for mk in mod["markers"] if mk["name"] == "primary trigger"][0]["instances"][0]
        head = [mk for mk in mod["markers"] if mk["name"] == "head"][0]["instances"][0]
        self.assertEqual(nodes[trig["node index"]]["name"], "bip01 r forearm")
        self.assertNotEqual(trig["node index"], head["node index"])
        self.assertGreater(trig["translation"][0], 0.3)   # 0.40 wu down the forearm: the cannon's mouth


if __name__ == "__main__":
    unittest.main()
