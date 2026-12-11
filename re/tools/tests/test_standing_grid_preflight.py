import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import standing_grid_preflight as grid


class StandingGridDraft(unittest.TestCase):
    def test_extended_rows_fit(self):
        for kind in range(grid.PLACEMENT_KINDS):
            row = grid.REQUESTS_HIGH_BASE + kind * grid.REQUEST_ROW_BYTES
            first = row + grid.STOCK_SLOTS * 8
            end = row + grid.GRID_CAPACITY * 8
            self.assertEqual(first, grid.REQUESTS_TAIL + kind * 0x100)
            self.assertEqual(end - first, 0x100)
            self.assertLessEqual(end, grid.EXPANDED_OWNER_SIZE)

    def test_owner_access_keeps_stock_bytes(self):
        for _, stock, body, _ in grid.owner_access_trampoline_bodies():
            self.assertIn(stock, body)
            self.assertIn(stock[:-4] + struct.pack('<i', grid.GRID_OWNER_TAIL), body)
            self.assertEqual((body[0], body[-1]), (0x9c, 0x9d))

    def test_invalid_registration_and_lookup_follow_the_guard(self):
        register, _, lookup = grid.request_trampoline_bodies()[:3]
        body = register[2]
        self.assertEqual([i + 2 + body[i + 1] for i in (11, 16)], [len(body) - 5] * 2)
        self.assertEqual(body[-5:], bytes.fromhex('b8 01 00 00 00'))
        body = lookup[2]
        self.assertEqual([i + 2 + body[i + 1] for i in (6, 15)], [len(body)] * 2)
        self.assertEqual(body[:3], bytes.fromhex('45 31 e4'))

    def test_gated_registration_checks_high_publication(self):
        body = grid.request_trampoline_bodies(gate=True)[0][2]
        self.assertEqual(body[25:33], bytes(8))
        self.assertEqual(body[23:25], bytes.fromhex('49 bb'))

        def target(at):
            return at + 2 + body[at + 1]

        self.assertEqual(target(21), 39)
        self.assertEqual([target(i) for i in (11, 16, 37)], [len(body) - 5] * 3)
        check = body.index(bytes.fromhex('83 fb 20 72 0d'))
        store = body.index(bytes.fromhex('48 89 34 d9'), check)
        self.assertEqual([target(check + i) for i in (3, 10)], [store] * 2)
        self.assertEqual(target(check + 16), len(body) - 5)

    def test_formation_find_branches(self):
        _, _, body, _ = grid.garage_and_formation_trampoline_bodies()[-2]

        def target(at):
            return at + 2 + int.from_bytes(body[at + 1:at + 2], signed=True)

        self.assertEqual([target(16), target(32)], [len(body)] * 2)
        self.assertEqual([target(23), target(39)], [9, 25])
        self.assertEqual(body[-5:], bytes.fromhex('b8 ff ff ff ff'))

    def test_bad_owner_layout_refuses(self):
        for args in ((0xad7, 0xad8, 0xb20), (0xae0, 0xad8, 0xb1f), (0x80000000, 0xad8, 0x80000040)):
            with self.subTest(args=args), self.assertRaises(ValueError):
                grid.reader_replacements(*args)


if __name__ == '__main__':
    unittest.main()
