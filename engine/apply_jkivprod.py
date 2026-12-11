#!/usr/bin/env python3
"""Make the JKIV 1.00 prod client tree: a copy of vcne-vpshadow2 (client 8b6ab5d1) with a JKIV_PROD=1 build variant.

  python3 engine/apply_jkivprod.py ~/vcne-bench/engine/src/jkiv-prod      (tree = cp -a of src/vcne-vpshadow2)
  JKIV_PROD=1 bash engine/build_client.sh jkiv-prod jkiv-prod             (out/jkiv-prod/d3d9.prod.dll = the prod file)

Installs engine/jkiv_prod_client.py as native-wine/jkiv_prod_client.py and hooks frame260build.py:
  - JKIV_PROD=1 turns on the existing JKFLOW_PRODUCT structure (-DJKFLOW_PRODUCT=1, same-length build-path maps, the
    FLUSH_MIN_US ctor edit, the dxvk_cs.cpp / dxvk_hud_item.cpp product objects), but with jkiv_prod_client.transform
    as the source rewrite (JKIV env allowlist, Blur/speed.exe identity folded to false, log-text rewrites) and
    WITHOUT the JkFlow log.cpp object (that one gates DXVK logging on BLUR_LOGS; JKIV logs stay DXVK_LOG_LEVEL).
  - after the normal checks the linked DLL is stripped (mingw strip -s) to d3d9.prod.dll; the JkFlow product_scan
    (Blur product allowlist) is not run, tools/jkiv_rt/client_prodscan.py is the JKIV check.
JKIV_PROD unset: the build is byte-identical to the vcne-vpshadow2 build (client 8b6ab5d1). Idempotent.
"""
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
T = Path(sys.argv[1]).expanduser() / 'native-wine'
B = T / 'native288-claude/frame260build.py'
MARK = 'VCNE jkivprod'

EDITS = [
    ("PRODUCT = jkflow_product.PRODUCT\n",
     "PRODUCT = jkflow_product.PRODUCT\n"
     "# VCNE jkivprod: JKIV_PROD=1 = the JKIV 1.00 prod client (../jkiv_prod_client.py); unset: unchanged.\n"
     "JKIV = __import__('os').environ.get('JKIV_PROD') == '1'\n"
     "if JKIV:\n"
     "    import jkiv_prod_client  # noqa: E402\n"
     "    PRODUCT = True\n"),
    ("    text, removed = jkflow_product.rewrite_env(text, jkflow_product.CLIENT_ENV_KEEP)\n",
     "    if JKIV:   # VCNE jkivprod\n"
     "        return jkiv_prod_client.transform(text)\n"
     "    text, removed = jkflow_product.rewrite_env(text, jkflow_product.CLIENT_ENV_KEEP)\n"),
    ("        text = (TREE / rel).read_text()\n        assert '\\r\\n' not in text, rel\n",
     "        if JKIV and rel == 'src/util/log/log.cpp':   # VCNE jkivprod: DXVK logging unchanged (DXVK_LOG_LEVEL)\n"
     "            continue\n"
     "        text = (TREE / rel).read_text()\n        assert '\\r\\n' not in text, rel\n"),
    ("'-I../src/util/log')):\n",
     "'-I../src/util/log')) + (jkiv_prod_client.EXTRA_OBJECTS if JKIV else ()):   # VCNE jkivprod\n"),
    ("    if PRODUCT:\n        # The product file must hold no developer path, removed knob or build path.\n",
     "    if JKIV:   # VCNE jkivprod: stripped prod file next to the checked one\n"
     "        unused = [o[:80] for o, _ in jkiv_prod_client.LITERALS if o not in jkiv_prod_client.USED]\n"
     "        unused += [s for s in jkiv_prod_client.STUBS if s not in jkiv_prod_client.STUB_USED]\n"
     "        assert not unused, ('JKIV_PROD rewrites that matched nothing', unused)\n"
     "        (OUT / 'jkiv-strlit-review.txt').write_text(''.join('%s\\n  -> %s\\n' % kv for kv in sorted(jkiv_prod_client.STRLIT_CHANGED.items())))\n"
     "        prod = OUT / 'd3d9.prod.dll'\n"
     "        run([str(BASE / 'deps/rootfs/usr/bin/i686-w64-mingw32-strip'), '-s', '-o', str(prod), str(final)], cwd=OUT)\n"
     "        manifest.update(variant='JKIV_PROD', prod_dll=str(prod), prod_sha256=sha(prod), prod_bytes=prod.stat().st_size,\n"
     "                        env_removed=sorted(jkiv_prod_client.REMOVED), env_kept=sorted(jkiv_prod_client.CLIENT_KEEP),\n"
     "                        cflags=PRODUCT_CFLAGS)\n"
     "        (OUT / 'jkiv-manifest.json').write_text(json.dumps(manifest, indent=2) + '\\n')\n"
     "    if PRODUCT and not JKIV:\n        # The product file must hold no developer path, removed knob or build path.\n"),
    ("    (HERE / ('frame260-product-manifest.json' if PRODUCT else 'frame260-manifest.json'))",
     "    (HERE / ('frame260-jkiv-manifest.json' if JKIV else 'frame260-product-manifest.json' if PRODUCT else 'frame260-manifest.json'))"),
]


def main():
    s = B.read_text()
    assert '\r\n' not in s
    if MARK not in s:
        for old, new in EDITS:
            assert s.count(old) == 1, (old, s.count(old))
            s = s.replace(old, new)
        B.write_text(s)
    shutil.copyfile(HERE / 'jkiv_prod_client.py', T / 'jkiv_prod_client.py')
    print('jkivprod applied:', T)


if __name__ == '__main__':
    main()
