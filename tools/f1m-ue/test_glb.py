"""glb.py's mesh names and meshes-only copy for the editor import: python -m unittest discover -s tools/f1m-ue."""

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import glb  # noqa: E402


def doc():
    meshes = [{'name': n, 'primitives': [{'attributes': {'POSITION': 0}, 'material': 0}]}
              for n in ('wall_0.idf:sponsor_1', 'wall_0.idf:sponsor_1_x1:lod1', 'wall_1.idf:sponsor_1', 'road.idf',
                        'loose.idf:kerb_x2:lod2', 'unplaced.idf:bin')]
    nodes = [{'name': 'a', 'mesh': 0, 'translation': [1, 2, 3]}, {'name': 'b', 'mesh': 2}, {'name': 'c', 'mesh': 2},
             {'name': 'd', 'mesh': 3, 'children': [4]}, {'name': 'e', 'mesh': 0}]
    return {'asset': {'version': '2.0'}, 'meshes': meshes, 'nodes': nodes, 'scenes': [{'nodes': [0, 1, 2, 3]}],
            'materials': [{'name': 'asphalt', 'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}}}],
            'textures': [{'source': 0}], 'images': [{'uri': 'textures/a.png'}],
            'accessors': [{'bufferView': 0, 'componentType': 5126, 'count': 1, 'type': 'VEC3'}],
            'bufferViews': [{'buffer': 0, 'byteLength': 12}], 'buffers': [{'byteLength': 12}]}


class MeshNames(unittest.TestCase):
    def test_unplaced_lods_are_left_out_and_clashes_numbered_most_placed_first(self):
        names = glb.mesh_names(doc())
        self.assertNotIn(1, names)
        self.assertNotIn(4, names)
        self.assertEqual(names[0], 'sponsor_1')
        self.assertEqual(names[2], 'sponsor_1_2')
        self.assertEqual(names[3], 'road')
        self.assertEqual(names[5], 'bin')

    def test_a_cut_name_never_ends_in_an_underscore(self):
        self.assertEqual(glb.short_name('wall.idf:' + 'a' * 55 + '_b'), 'a' * 55)
        self.assertEqual(glb.short_name('x.idf:___'), 'Unnamed')

    def test_placed_meshes_are_those_on_scene_nodes(self):
        self.assertEqual(glb.placed_meshes(doc()), [0, 2, 3])


class MeshesOnly(unittest.TestCase):
    def test_each_mesh_once_under_its_own_name_with_no_transform_or_textures(self):
        d = doc()
        names = {i: n for i, n in glb.mesh_names(d).items() if i in set(glb.placed_meshes(d))}
        out = glb.meshes_only(d, names)
        self.assertEqual([n['name'] for n in out['nodes']], ['sponsor_1', 'sponsor_1_2', 'road'])
        self.assertEqual([m['name'] for m in out['meshes']], ['sponsor_1', 'sponsor_1_2', 'road'])
        self.assertTrue(all(set(n) == {'name', 'mesh'} for n in out['nodes']))
        self.assertEqual(out['materials'], [{'name': 'asphalt'}])
        self.assertNotIn('images', out)
        with tempfile.TemporaryDirectory() as t:
            path = os.path.join(t, 'm.glb')
            glb.write(path, out, b'\0' * 12)
            back, binary = glb.read(path)
        self.assertEqual(back['nodes'], out['nodes'])
        self.assertEqual(len(binary), 12)


if __name__ == '__main__':
    unittest.main()
