"""Bake the bridge tiger and both states of the injured creature."""
import struct
import numpy as np
from import_resources import ROOT, Glb
from chapter1_geometry import geometry


def frames():
    tiger = Glb('Story_Creatures/Bridge_Boss_Tiger')
    idle = tiger.geometry('Idle')
    origin = np.array([0, 0, idle[:, 2].min()])
    height = np.ptp(idle[:, 2])
    for clip in ('Idle', 'Walk', 'Run', 'Attack_Slash_L', 'Attack_Slash_R', 'Attack_Rear_Slam', 'Hit'):
        loop = clip in ('Idle', 'Walk', 'Run')
        for i in range(8):
            mesh = geometry(tiger, clip=clip, phase=i/(8 if loop else 7),
                            alert=clip not in ('Idle', 'Walk'))
            mesh[:, :3] = (mesh[:, :3] - origin) / height
            yield f'Tiger/{clip}/{i}', mesh

    # Preserve the live tiger's pivot and scale through the fall and resting pose.
    for i in range(8):
        mesh = geometry(tiger, clip='Death', phase=i/7)
        mesh[:, :3] = (mesh[:, :3] - origin) / height
        yield f'Tiger/Death/{i}', mesh
    mesh = geometry(Glb('Story_Creatures/Bridge_Boss_Tiger_Fallen'))
    mesh[:, :3] = (mesh[:, :3] - origin) / height
    yield 'Tiger/Fallen', mesh

    name = 'Story_Creatures/Chapter1_Injured_Quadruped'
    injured = Glb(name)
    base = injured.geometry('Injured_Breathing')[:, :3]
    origin = (base.min(0) + base.max(0)) / 2
    origin[2] = base[:, 2].min()
    height = np.ptp(Glb('Fox').geometry('Idle')[:, 2])
    for i in range(8):
        mesh = geometry(injured, clip='Injured_Breathing', phase=i/8)
        mesh[:, :3] = (mesh[:, :3] - origin) / height
        yield f'Injured/{i}', mesh
    mesh = geometry(Glb(name + '_Closed'))
    mesh[:, :3] = (mesh[:, :3] - origin) / height
    yield 'Injured/Closed', mesh


if __name__ == '__main__':
    path = ROOT / 'story_creatures.far'
    temp = path.with_suffix('.tmp')
    with temp.open('wb') as out:
        out.write(b'FARMESH1' + bytes(4))
        for count, (key, mesh) in enumerate(frames(), 1):
            assert 0 < len(mesh) <= 100000 and len(mesh) % 3 == 0 and np.isfinite(mesh).all()
            out.write(struct.pack('<II', len(key), len(mesh)) + key.encode('ascii'))
            out.write(mesh.astype('<f4').tobytes())
        out.seek(8)
        out.write(struct.pack('<I', count))
    temp.replace(path)
