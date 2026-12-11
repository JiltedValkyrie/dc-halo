/* Level glue under test does not show effects: F-NET-SHOT-FX is cosmetic, pinned by tests/test_net_shot_fx.py. */
#define mp_fx_note(...) ((void)0)
#define mp_fx_shot(m, e, t) ((void)(m), (void)(e), (void)(t))
#define mp_fx_muzzle(slot, eye, dir) ((void)(dir), (eye))
#define fx_muzzle(fx, pos, plasma) ((void)(fx), (void)(pos), (void)(plasma))
#define mp_fx_guest(r, w, ev, eye, ...) ((void)(eye))
#define mp_fx_show_blast(...) ((void)0)
