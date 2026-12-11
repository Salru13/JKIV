#!/usr/bin/env python3
"""Host tests for engine/jkiv_prod_server.py (the JKIV_PROD server source pass).  python3 -I engine/server/test_jkiv_prod_server.py"""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'engine'))
sys.path.insert(0, str(ROOT / 'tools' / 'jkiv_rt'))
import engine_prod  # noqa: E402
import jkiv_prod_server as j  # noqa: E402


def T(s):
    return j.transform(s, {})


class Pass(unittest.TestCase):
    def test_literal_map_is_the_twins(self):
        # every string the twin rewrote in 1bfd8c92 maps to the twin's string, apart from the extra word pass
        for old in ['DXVK_PS4_PRESENT_DIAG', 'BLUR_LOG_DIR', '/data/blurdev/grab.raw', '/data/JkVice/engine',
                    '/data/JkVice/engine/dxn_switch.txt', '/data/orbis-env.txt', 'BLUR_LOGS', 'DXVK_PS4_CENSUS',
                    '/data/orbis-compat/', '/data/retroarch-glcore-env.txt']:
            self.assertEqual(j.literal(old), engine_prod.rewrite(old), old)
        self.assertEqual(j.literal('/data/JkVice/engine/dxn_switch.txt'), '/data/JKIV/System/engine/flags.txt')
        self.assertEqual(j.literal('/app0/Blur.exe'), '/app0/Jkiv.exe')
        self.assertEqual(j.literal('menu: nfs viewpar'), 'menu: spd viewpar')

    def test_launcher_knobs_kept(self):
        for k in ('DXVK_PS4_FPS_HUD', 'DXVK_PS4_LOGS', 'DXVK_PS4_LOG_DIR', 'DXVK_PS4_PACE', 'DXVK_PS4_STATE_CACHE_DIR',
                  'DXVK_PS4_RACE_LOCK', 'DXVK_PS4_LATENCY_SAMPLE', 'BLUR_LOGS', 'BLUR_LOG_DIR'):
            self.assertFalse(j.unset_name(k), k)
        for k in ('DXVK_PS4_DIAG', 'DXVK_PS4_FRAME_LOG', 'DXVK_PS4_CENSUS', 'DXVK_PS4_NFS_VIEWPAR',
                  'DXVK_PS4_BLUR_FULLSCREEN', 'NFS_PACE', 'DXVK_PS4_MAIN_SLICES_DIAG'):
            self.assertTrue(j.unset_name(k), k)

    def test_env_reads(self):
        self.assertEqual(T('a = getenv("DXVK_PS4_DIAG");'), 'a = ((const char*)nullptr);')
        self.assertEqual(T('a = std::getenv("DXVK_PS4_DIAG");'), 'a = ((const char*)nullptr);')
        self.assertEqual(T('a = ::getenv("DXVK_PS4_DIAG");'), 'a = ((const char*)nullptr);')
        self.assertEqual(T('s = env::getEnvVar("DXVK_PS4_BLUR_FULLSCREEN");'), 's = std::string();')
        self.assertEqual(T('a = getenv("DXVK_PS4_PACE");'), 'a = getenv("DXVK_PS4_PACE");')
        self.assertEqual(T('a = getenv("BLUR_LOGS");'), 'a = getenv("JKIV_LOGS");')

    def test_identifiers_comments_includes(self):
        self.assertEqual(T('void blurCtxViewSet260(); BlurVpBatch260 b; g_nfsX = Jk4Y;'),
                         'void jkivCtxViewSet260(); JkivVpBatch260 b; g_spdX = JkxY;')
        self.assertEqual(T('// Blur nfs "x"\n/* blur \' */ int a;'), '// Blur nfs "x"\n/* blur \' */ int a;')
        self.assertEqual(T('#include "blur_latency_269.h"\n'), '#include "blur_latency_269.h"\n')
        self.assertEqual(T("char c = '\"'; const char* s = \"Blur\";"), "char c = '\"'; const char* s = \"Jkiv\";")
        self.assertEqual(T('#ifdef JKFLOW_PRODUCT\n'), '#ifdef JKFLOW_PRODUCT\n')
        self.assertEqual(T('x = R"(\\\\foo\\.exe$)";'), 'x = R"(\\\\foo\\.exe$)";')

    def test_dead_open(self):
        self.assertEqual(T('if (FILE* f = std::fopen("/data/blurdev/blur_logs.on", "rb")) {}'),
                         'if (FILE* f = ((FILE*)nullptr)) {}')
        self.assertEqual(T('f = fopen("/data/JkVice/engine/dxn_switch.txt", "rb");'),
                         'f = fopen("/data/JKIV/System/engine/flags.txt", "rb");')

    def test_idempotent(self):
        s = 'x = getenv("BLUR_LOGS"); blurA(); y = "/data/blurdev/grab.req";'
        self.assertEqual(T(T(s)), T(s))

    def test_postlink_equal_length(self):
        for o, n, _ in j.postlink_edits():
            self.assertEqual(len(o), len(n))
        self.assertIn((b'/home/runner/', b'/build/ci-rt/', None), j.postlink_edits())


if __name__ == '__main__':
    unittest.main()
