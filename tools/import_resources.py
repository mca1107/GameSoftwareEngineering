"""Bake the supplied glTF meshes/skin clips into the game's versioned mesh library.
Run explicitly after changing GLBs; no Blender or game execution is required.
Requires numpy. Original .blend/.glb/.png files are never modified.
"""
import json
import struct
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parents[1] / 'FoxAndRose/Resources/FAR_LowPoly_Kit'
EYE_STATES = json.loads((ROOT / 'creature_eye_states.json').read_text(encoding='utf-8-sig'))


def rotation(q):
    x, y, z, w = np.array(q) / np.linalg.norm(q)
    return np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
                     [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                     [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])


class Glb:
    def __init__(self, name):
        raw = (ROOT / (name + '.glb')).read_bytes()
        assert raw[:4] == b'glTF'
        size = struct.unpack_from('<I', raw, 12)[0]
        self.doc = json.loads(raw[20:20+size])
        self.binary = raw[28+size:]
        self.cache = {}

    def accessor(self, index):
        if index in self.cache:
            return self.cache[index]
        a = self.doc['accessors'][index]
        assert 'sparse' not in a
        v = self.doc['bufferViews'][a['bufferView']]
        dtype = {5126:'<f4', 5125:'<u4', 5123:'<u2', 5121:'u1'}[a['componentType']]
        width = {'SCALAR':1, 'VEC2':2, 'VEC3':3, 'VEC4':4, 'MAT4':16}[a['type']]
        item = np.dtype(dtype).itemsize
        result = np.ndarray((a['count'], width), dtype=dtype, buffer=self.binary,
                            offset=v.get('byteOffset',0)+a.get('byteOffset',0),
                            strides=(v.get('byteStride',width*item),item)).copy()
        if a.get('normalized'):
            result = result / np.iinfo(dtype).max
        self.cache[index] = result
        return result

    def geometry(self, clip=None, phase=0, select=lambda name: True, alert=False):
        nodes = self.doc['nodes']
        poses = [{key:np.array(n.get(key,default),float) for key,default in
                  [('translation',[0,0,0]),('rotation',[0,0,0,1]),('scale',[1,1,1])]}
                 for n in nodes]
        if clip:
            anim = next(a for a in self.doc['animations'] if a['name'] == clip)
            duration = max(float(self.accessor(s['input'])[-1,0]) for s in anim['samplers'])
            t = duration * phase
            for channel in anim['channels']:
                sampler = anim['samplers'][channel['sampler']]
                assert sampler.get('interpolation','LINEAR') in ('LINEAR','STEP')
                times = self.accessor(sampler['input'])[:,0]
                values = self.accessor(sampler['output'])
                b = min(int(np.searchsorted(times,t,side='right')), len(times)-1)
                a = max(0,b-1)
                f = np.clip((t-times[a]) / max(1e-8,times[b]-times[a]),0,1)
                if sampler.get('interpolation') == 'STEP':
                    f = 0
                va, vb = values[a].copy(), values[b].copy()
                path = channel['target']['path']
                if path == 'rotation' and np.dot(va,vb) < 0:
                    vb = -vb
                poses[channel['target']['node']][path] = va*(1-f)+vb*f
        parents = {c:i for i,n in enumerate(nodes) for c in n.get('children',[])}
        worlds = {}
        def world(i):
            if i not in worlds:
                p = poses[i]
                m = np.eye(4)
                if 'matrix' in nodes[i]:
                    m = np.array(nodes[i]['matrix']).reshape(4,4).T
                else:
                    m[:3,:3] = rotation(p['rotation']) @ np.diag(p['scale'])
                    m[:3,3] = p['translation']
                worlds[i] = world(parents[i]) @ m if i in parents else m
            return worlds[i]
        result = []
        for i,n in enumerate(nodes):
            if 'mesh' not in n or not select(n.get('name','')):
                continue
            for primitive in self.doc['meshes'][n['mesh']]['primitives']:
                assert primitive.get('mode',4) == 4
                attrs = primitive['attributes']
                xyz = self.accessor(attrs['POSITION'])
                points = np.column_stack((xyz,np.ones(len(xyz))))
                if 'skin' in n:
                    skin = self.doc['skins'][n['skin']]
                    inverse = self.accessor(skin['inverseBindMatrices']).reshape(-1,4,4).transpose(0,2,1)
                    matrices = np.array([world(j) @ inverse[k] for k,j in enumerate(skin['joints'])])
                    joints = self.accessor(attrs['JOINTS_0']).astype(int)
                    weights = self.accessor(attrs['WEIGHTS_0'])
                    points = np.einsum('nvij,nj,nv->ni', matrices[joints], points, weights)
                else:
                    points = points @ world(i).T
                idx = self.accessor(primitive['indices']).flatten().astype(int)
                triangles = points[idx,:3].reshape(-1,3,3)
                color = self.doc['materials'][primitive['material']].get('pbrMetallicRoughness',{}).get('baseColorFactor',[1,1,1,1])
                if alert and n.get('name','').startswith(('Eye_', 'Amber eye')):
                    color = EYE_STATES['chasing_player']['base_color']
                # Convert glTF Y-up to the game's XY ground / Z-up coordinates.
                triangles = triangles[:,:,[0,2,1]]
                normal = np.cross(triangles[:,1]-triangles[:,0], triangles[:,2]-triangles[:,0])
                normal /= np.maximum(np.linalg.norm(normal,axis=1)[:,None],1e-8)
                light = .65 + .35*np.abs(normal @ np.array([-.4,-.3,.866]))
                rgb = np.power(np.array(color[:3]),1/2.2)[None,:] * light[:,None]
                colors = np.repeat(np.column_stack((rgb,np.full(len(rgb),color[3])))[:,None,:],3,axis=1)
                result.append(np.concatenate((triangles,colors),axis=2).reshape(-1,7))
        return np.concatenate(result)


def main():
    entries = []
    fox = Glb('Fox').geometry('Idle', 0)
    anthro_height = np.ptp(fox[:, 2])
    for name in ['Fox','Cat','Ape','Bear','Merchant']:
        glb = Glb(name)
        base = glb.geometry('Idle',0)
        low, high = base[:,:3].min(0), base[:,:3].max(0)
        origin = np.array([(low[0]+high[0])/2, (low[1]+high[1])/2, low[2]])
        height = high[2]-low[2]
        # A shared scale preserves authored relative heights, including Merchant v1.1.
        if name in ('Fox', 'Cat', 'Merchant'):
            height = anthro_height
        clips = ['Idle','Walk','Run','Death']
        if name == 'Merchant':
            clips += ['Talk', 'Trade']
        for clip in clips:
            for frame in range(8):
                mesh = glb.geometry(clip, frame/7 if clip in ('Death', 'Trade') else frame/8)
                mesh[:,:3] = (mesh[:,:3]-origin)/height
                entries.append((f'{name}/{clip}/{frame}',mesh))
        if name in ('Ape', 'Bear'):
            for frame in range(8):
                mesh = glb.geometry('Run', frame/8, alert=True)
                mesh[:,:3] = (mesh[:,:3]-origin)/height
                entries.append((f'{name}/Alert/{frame}',mesh))
    residents = json.loads((ROOT / 'Village_NPCs/manifest.json').read_text(encoding='utf-8-sig'))
    assert {entry['id'] for entry in residents} == set('ABCDEF')
    for resident in residents:
        glb = Glb('Village_NPCs/' + resident['file'])
        base = glb.geometry('Idle', 0)
        low, high = base[:, :3].min(0), base[:, :3].max(0)
        origin = np.array([(low[0] + high[0]) / 2, (low[1] + high[1]) / 2, low[2]])
        for clip in ('Idle', 'Walk'):
            for frame in range(8):
                mesh = glb.geometry(clip, frame / 8)
                # Normalize all residents against Fox, preserving child and elderly proportions.
                mesh[:, :3] = (mesh[:, :3] - origin) / anthro_height
                entries.append((f"Resident{resident['id']}/{clip}/{frame}", mesh))
    glb = Glb('Environment')
    groups = {
        'Crate':lambda n:n in ['Supply_Crate','Crate_Band','Crate_Band.001'],
        'Bed':lambda n:n.startswith('Bed_'),
        'Table':lambda n:n.startswith('Table_'),
        'Pine':lambda n:n.startswith('Conifer_') or n=='Tree_Trunk',
        'RoundTree':lambda n:n in ['Round_Crown','Tree_Round_Trunk'],
        'Grass':lambda n:n.startswith('Grass_'),
        'Rock':lambda n:n=='Rock_0',
        'Wall':lambda n:n in ['Wall_Foundation_0','Wall_Panel_0'],
        'Roof':lambda n:n.startswith('Roof_Sheet_'),
        'Floor':lambda n:n=='Floor_2m_concrete',
        'Door':lambda n:n=='Door_Leaf',
    }
    for name,select in groups.items():
        mesh = glb.geometry(select=select)
        low, high = mesh[:,:3].min(0), mesh[:,:3].max(0)
        mesh[:,:3] = (mesh[:,:3]-low)/np.maximum(high-low,1e-6)
        entries.append((name,mesh))
    target = ROOT / 'meshes.far'
    with target.open('wb') as out:
        out.write(b'FARMESH1'+struct.pack('<I',len(entries)))
        for name,mesh in entries:
            assert np.isfinite(mesh).all() and len(mesh)%3 == 0
            key = name.encode('ascii')
            out.write(struct.pack('<II',len(key),len(mesh)))
            out.write(key)
            out.write(mesh.astype('<f4').tobytes())
    print(f'{len(entries)} meshes/frames, {target.stat().st_size} bytes: {target}')


if __name__ == '__main__':
    main()
