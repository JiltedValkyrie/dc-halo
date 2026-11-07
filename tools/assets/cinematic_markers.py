"""Source marker transforms for objects_scripting_attach / unit_enter_seat.

OpenCE objects.c object_attach_to_marker aligns markers; units.c unit_enter_seat
uses the vehicle seat's marker name. Preserve parent node for animated parents.
"""
import numpy as np
import halotags as ht
from anim_lib import quat_matrix


def matrix(q, p):
    m = np.eye(4)
    m[:3, :3] = quat_matrix(np.asarray(q)).T  # OpenCE quaternion convention
    m[:3, 3] = p
    return m


def quaternion(m):
    # Convert transpose to conventional xyzw, then use OpenCE's matrix builder.
    r = m[:3, :3].T
    q = np.empty(4)
    if np.trace(r) > 0:
        s = np.sqrt(1 + np.trace(r)) * 2
        q[:] = [(r[2, 1]-r[1, 2])/s, (r[0, 2]-r[2, 0])/s,
                (r[1, 0]-r[0, 1])/s, s/4]
    else:
        i = int(np.argmax(np.diag(r))); j = (i+1) % 3; k = (i+2) % 3
        s = np.sqrt(1+r[i, i]-r[j, j]-r[k, k]) * 2
        q[i] = s/4; q[j] = (r[i, j]+r[j, i])/s
        q[k] = (r[i, k]+r[k, i])/s; q[3] = (r[k, j]-r[j, k])/s
    return q / np.linalg.norm(q)


class Markers:
    def __init__(self, inventory, map_name='a10'):
        self.map = ht.load_map(map_name)
        self.tags = {t.index: t for t in self.map.tags}
        self.inventory = inventory

    def object_tag(self, index):
        row = self.inventory['object names'][index]
        kind = row['object type']
        kind = {'device machine': 'machine', 'device control': 'control'}.get(kind, kind)   # the inventory's OpenCE object type names (build_cinematics.py KINDS)
        plural = {'biped': 'bipeds', 'vehicle': 'vehicles', 'scenery': 'scenery', 'equipment': 'equipment',
                  'weapon': 'weapons', 'machine': 'machines', 'control': 'controls'}[kind]
        p = self.inventory[plural][row['object index']]
        return self.tags[self.inventory[kind+' palette'][p['type']]['name']['tag_index'] & 65535]

    def marker(self, model, name, absent_ok=False):
        if not name:
            return -1, np.eye(4)
        key = name.lower()   # #57: models.c:785 model_find_marker compares with _stricmp (the Pelican seat's 'camera P-riderLM' is the model's 'camera p-riderlm')
        for marker in model.node['markers']:
            if marker['name'].lower() == key and marker['instances']:
                mk = marker['instances'][0]
                return mk['node index'], matrix(mk['rotation'], mk['translation'])
        for region in model.node['regions']:
            for perm in region['permutations']:
                for mk in perm['markers']:
                    if mk['name'].lower() == key:
                        return mk['node index'], matrix(mk['rotation'], mk['translation'])
        if absent_ok:   # objects.c:2123 object_get_marker_by_name: no such marker -> node 0, identity node matrix, the object's own node 0 frame
            return 0, np.eye(4)
        raise ValueError(f'{model.path}: attachment marker {name!r} absent')

    def attachment(self, parent, parent_name, child, child_name, absent_ok=False):
        pm = self.object_tag(parent).node['model'].tag
        cm = self.object_tag(child).node['model'].tag
        return self.attachment_models(pm, parent_name, cm, child_name, absent_ok)

    def attachment_models(self, pm, parent_name, cm, child_name, absent_ok=False):
        """attachment() from the two model tags (a held weapon is no named scenario object)."""
        node, local = self.marker(pm, parent_name, absent_ok)
        child_node, child_matrix = self.marker(cm, child_name, absent_ok)
        if child_node >= 0:
            world = []
            for n in cm.node['nodes']:
                m = matrix(n['default rotation'], n['default translation'])
                p = n['parent node index']
                world.append(world[p] @ m if p >= 0 else m)
            child_matrix = world[child_node] @ child_matrix
        local = local @ np.linalg.inv(child_matrix)
        return (*local[:3, 3], *quaternion(local), float(node))

    def seat_row(self, parent, label):
        seats = self.object_tag(parent).node['seats']
        # OpenCE units.c unit_scripting_enter_vehicle / vehicle_scripting_load_magic compare labels with _stricmp (the warthog tag says "W-driver", the scripts "w-driver")
        seat = next((s for s in seats if not label or (s['label'] or '').lower() == label.lower()), None)
        if seat is None:
            raise ValueError(f'object {parent}: seat {label!r} absent')
        return seat

    def seat(self, parent, label):
        return self.seat_row(parent, label)['marker name']
