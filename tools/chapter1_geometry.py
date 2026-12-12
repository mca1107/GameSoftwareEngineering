"""Bake embedded base-color textures into static FAR vertex colors.

Subdivision is offline only. No extra runtime texture dependencies or per-frame
image sampling are introduced. glTF UVs and sampler wrap modes are preserved.
"""
import io
import numpy as np
from PIL import Image


def geometry(glb, select=lambda name: True, **pose):
    mesh = glb.geometry(select=select, **pose)
    cursor = 0
    result = []
    images = {}
    for node in glb.doc['nodes']:
        if 'mesh' not in node or not select(node.get('name', '')):
            continue
        for primitive in glb.doc['meshes'][node['mesh']]['primitives']:
            indices = glb.accessor(primitive['indices']).flatten().astype(int)
            part = mesh[cursor:cursor + len(indices)]
            cursor += len(indices)
            material = glb.doc['materials'][primitive['material']]
            texture_info = material.get('pbrMetallicRoughness', {}).get('baseColorTexture')
            if not texture_info:
                result.append(part)
                continue
            texture = glb.doc['textures'][texture_info['index']]
            image_id = texture['source']
            if image_id not in images:
                view = glb.doc['bufferViews'][glb.doc['images'][image_id]['bufferView']]
                offset = view.get('byteOffset', 0)
                data = glb.binary[offset:offset + view['byteLength']]
                images[image_id] = np.asarray(Image.open(io.BytesIO(data)).convert('RGBA'), float) / 255
            image = images[image_id]
            sampler = glb.doc.get('samplers', [{}])[texture.get('sampler', 0)]
            transform = texture_info.get('extensions', {}).get('KHR_texture_transform', {})
            uv_set = transform.get('texCoord', texture_info.get('texCoord', 0))
            uv = glb.accessor(primitive['attributes']['TEXCOORD_' + str(uv_set)])[indices]
            uv *= np.array(transform.get('scale', [1, 1]))
            angle = transform.get('rotation', 0)
            uv = uv @ np.array([[np.cos(angle), np.sin(angle)], [-np.sin(angle), np.cos(angle)]])
            uv += np.array(transform.get('offset', [0, 0]))
            faces = np.concatenate((part, uv), axis=1).reshape(-1, 3, 9)
            finished = []
            pending = list(faces)
            while pending:
                face = pending.pop()
                a, b, c = face
                length = max(np.linalg.norm(a[:3]-b[:3]), np.linalg.norm(b[:3]-c[:3]), np.linalg.norm(c[:3]-a[:3]))
                if length > 0.65:
                    ab, bc, ca = (a+b)/2, (b+c)/2, (c+a)/2
                    pending.extend([np.array(t) for t in [(a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)]])
                else:
                    finished.append(face)
            sampled = np.array(finished).reshape(-1, 9)
            uv = sampled[:, 7:9].copy()
            for axis, key in enumerate(('wrapS', 'wrapT')):
                wrap = sampler.get(key, 10497)
                if wrap == 33071:
                    uv[:, axis] = np.clip(uv[:, axis], 0, 1)
                elif wrap == 33648:
                    uv[:, axis] = 1 - np.abs(np.mod(uv[:, axis], 2) - 1)
                else:
                    uv[:, axis] = np.mod(uv[:, axis], 1)
            xy = uv * np.array([image.shape[1]-1, image.shape[0]-1])
            lo = xy.astype(int)
            hi = np.minimum(lo+1, [image.shape[1]-1, image.shape[0]-1])
            f = xy-lo
            color = (image[lo[:,1],lo[:,0]]*(1-f[:,0,None]) + image[lo[:,1],hi[:,0]]*f[:,0,None])*(1-f[:,1,None])
            color += (image[hi[:,1],lo[:,0]]*(1-f[:,0,None]) + image[hi[:,1],hi[:,0]]*f[:,0,None])*f[:,1,None]
            sampled[:,3:7] *= color
            result.append(sampled[:,:7])
    assert cursor == len(mesh)
    return np.concatenate(result)
