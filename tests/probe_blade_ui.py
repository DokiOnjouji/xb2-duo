#!/usr/bin/env python3
"""Temporary probe for the P4.3 grouped blade UI screens."""
from __future__ import annotations
import json, sys, shutil
from pathlib import Path
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from run_p4_host_sim import HOST, PKG, TITLE, PREFIX
from p23host import Session, top_tab, home_tile, doc_filter, doc_row, doc_next, doc_back, detail_next, DETAIL_BACK

out = HERE.parent / "build-release/tests/p43-blade-ui-probe"
if out.exists(): shutil.rmtree(out)
out.mkdir(parents=True)
for wide in (True, False):
    W=1440 if wide else 1240
    tag="wide" if wide else "narrow"
    s=Session(str(HOST),str(PKG),TITLE,PREFIX,str(out/tag),canvas_alt=not wide)
    s.sample(); s.tap(top_tab(1,W)); s.tap(home_tile(1,W)); s.sample()
    sn=s.snap
    print(tag,"after tile",{k:sn.get(k) for k in ["xc2.screen","xc2.doc.bucket","xc2.doc.filter","xc2.doc.total","xc2.doc.first","xc2.detail.id"]})
    s.shot(tag+"-blade-group1",False,sample=False)
    for i in range(1,7):
        s.tap(doc_filter(i-1,6,W)); s.sample()
        sn=s.snap
        print(tag,"filter",i,{k:sn.get(k) for k in ["xc2.doc.filter","xc2.doc.total","xc2.doc.first"]})
        s.shot(f"{tag}-blade-group{i}",False,sample=False)
    s.tap(doc_filter(0,6,W)); s.sample() # first group again
    s.tap(doc_row(0,W,6)); s.sample()
    sn=s.snap
    print(tag,"detail",{k:sn.get(k) for k in ["xc2.screen","xc2.detail.id","xc2.detail.blade.sections","xc2.detail.blade.section","xc2.detail.blade.section_name","xc2.detail.pages_total","xc2.detail.tabs"]})
    s.shot(tag+"-blade-3208-basic",False,sample=False)
