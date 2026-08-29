import unittest

from prepare_host_assets import INCGFX, strip_c_comments


class PrepareHostAssetsTest(unittest.TestCase):
    def test_comments_are_not_treated_as_assets(self):
        text = '''
        // INCGFX_U16("graphics/disabled.pal", ".gbapal")
        /* INCGFX_U8("graphics/also_disabled.png", ".4bpp") */
        static const u16 active[] = INCGFX_U16("graphics/active.pal", ".gbapal");
        '''
        cleaned = strip_c_comments(text)
        self.assertNotIn("disabled", cleaned)
        matches = INCGFX.findall(strip_c_comments(text))
        self.assertEqual([match[1] for match in matches], ["graphics/active.pal"])


if __name__ == "__main__":
    unittest.main()
