#!/usr/bin/env python3
"""Write the machine-readable corrected device/replay summary for the P4 evidence run."""
from __future__ import annotations

import json
from pathlib import Path

EV = Path(__file__).resolve().parents[1] / "evidence/20261226-1428-p4-resource-integration/analysis"
PKG_HASH = "8abbfb8942895a24f07ab95bf60b87e78c948b451d104154349304903f19ee53"
MANIFEST_HASH = "fdde11b1b98abe43fd592075c9b01bffc549a660da82a0d1bb4d741fb4deaffd"
SO_HASH = "e1840949b4de223a905d5a019e6c060acdc133b694e0e7b63013f79297f7781e"
MAP_HASH = "07f4cc9ba9d6dfe27623aeced2705ab6878f6c3dcc6a84e792ff11342a6571f9"
LOCAL_HASH = "eeae97bd195bbf29a6c02190d83bcf9bfe97055175cb3db883723f1ac01feed6"
MEMBERS = {
    "package.json": PKG_HASH, "dualscreen/manifest.json": MANIFEST_HASH,
    "dualscreen/modules/android-arm64-v8a/0100F3400332C000.so": SO_HASH,
    "dualscreen/map-enhancement/catalog.bin": MAP_HASH,
    "dualscreen/local-enhancement/catalog.bin": LOCAL_HASH,
}

obj = {
    "schema": "xc2duo-p4-device-summary@2",
    "device": {"model": "Retroid Pocket Duo Lite Plus", "android": "16", "adb_serial": "8707947a"},
    "package_identity_confirmation": {
        "p4_zip_sha256": "66e7c204d1b921a57dbedc33b9ac66d34df75cd6cc1f84c90ff9f1bba2ca18ba",
        "p4_version": "1.1.0-map-preview.2",
    },
    "peanuts_native_0_2_3": {
        "host_package": "dev.nxnative.android.peanuts", "versionName": "0.2.3",
        "role": "Actual Peanuts app for all earlier P4 basemap/detail evidence and the adapted replay; earlier QA label corrected.",
        "normal_ui_install": True, "in_use": True, "active_pack_members": 304,
        "installed_member_sha256": MEMBERS,
        "save_import": {
            "provided_by_user_on_device": True,
            "method": "Peanuts Native Saves -> Import save -> A save folder -> DocsUI xc2-save-import-p4 -> Restore confirmation",
            "files": "bf2option.sav 136 B; bf2savefile.sav 1,207,696 B",
            "backup_before_restore": "/storage/emulated/0/rom/switch/ゼノブレイド２/save-backups/0100F3400332C000/20261226-172930-before-restore",
            "continue_loaded": True, "no_host_pull_or_upload": True,
        },
        "soft_textures": True,
        "replay": {
            "schema": "xc2duo-p4-peanuts-adapted-replay@1",
            "inputs": 162, "shots": 201, "errors": 0, "elapsed_seconds": 2296.1,
            "audit_checks": "25/25 existence/dimension",
            "map_marker_confirmed_windows": ["f08", "f05", "f06", "f03", "g05"],
            "valid_follow_state_confirmed_windows": ["f08", "f05", "f06", "f03", "c03", "g02", "g05"],
            "missed_or_not_visually_captured": {
                "f01": "adapted movement overshot the valid envelope; 092 map frame shows f03 + CACHE_MISMATCH",
                "f07": "adapted movement did not reach f07 valid window; 104 map frame shows f01/OOB area",
                "c03": "post-map follow valid ma05a_c_03; 122 map frame had natural CACHE_MISMATCH, so no marker map frame",
                "g02": "post-map follow valid ma05a_f02; 136 map frame had natural CACHE_MISMATCH, so no marker map frame",
            },
        },
        "earlier_manual_map_screenshots": {
            "six_argentum": "050/051 shots", "three_gormott": "054 shots",
            "note": "manual floor basemap proof only; not player-marker proof",
        },
        "local_detail_verified": {"3259_with_image": True, "3226_no_image_text_fallback": True},
    },
    "peanuts_qa_0_2_2_1": {
        "host_package": "dev.nxnative.android.xc2duoqa", "versionName": "0.2.2.1",
        "save_import": {
            "method": "same normal Saves/Import flow into QA app storage",
            "backup_before_restore": "/storage/emulated/0/rom/switch/ゼノブレイド２/save-backups/0100F3400332C000/20261226-172636-before-restore",
            "files_imported": True,
        },
        "p4_install": False,
        "runtime": {
            "blocked": True,
            "error": "not-supported: dm_game_profile_t size mismatch; pack built by app 0.2.3, host is 0.2.2.1",
            "attempted_normal_rebuild": "Build -> Rebuild said Already built; no fix",
        },
        "rollback_archive_retained": {"1.0.0": 268, "0.8.0-rc1": 268},
    },
    "eden_duo_1_4_2": {
        "host_package": "dev.igawa6.edenduo", "versionName": "1.4.2",
        "normal_ui_install": True,
        "installed_addon": "XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.2",
        "installed_files": 304, "installed_member_sha256": MEMBERS,
        "content_uri_fix": {
            "method": "Eden folder picker reselected existing /storage/emulated/0/rom/switch and granted access; DLC 1..6 and Update 3.0.1 preserved",
            "verified": "custom-config launch loaded base/update/DLC; P4 module loaded and aux window attached",
        },
        "memory_blocker_workaround": [
            "closed recents", "set per-game resolution 0.75X (540p/810p) via Eden UI",
            "rebooted Android to clear memory pressure",
        ],
        "runtime": {
            "verified": True, "p4_live_window": "17:46-18:19 Asia/Hong_Kong (replay part until ~18:39 by host clock)",
            "module_log": "DSMod module loaded XC2-Duo P4 Map Preview Companion (ABI 1); aux window attached (1280x960)",
        },
        "save_used": "existing Eden device save at g05 OOB (no host save pull/upload)",
        "manual_g05": {
            "valid_move_oob": True,
            "valid_coords": ["65.131,84.049,-537.702", "65.176,84.076,-537.206"],
            "oob": "65.074,84.020,-538.198 OUT_OF_BOUNDS; marker cleared while real basemap remains",
        },
        "replay": {
            "schema": "xc2duo-p4-eden-replay@1",
            "inputs": 153, "shots": 193, "errors": 0, "elapsed_seconds": 2185.1,
            "audit_checks": "25/25 existence/dimension",
            "map_marker_confirmed_windows": ["f08", "f05", "f06", "f03", "c03", "g02", "g05"],
            "missed": {
                "f01": "recipe diverged at f03 scene-reset landing; 092 f01 map frame still shows f03/LAYER_UNVERIFIED",
                "f07": "recipe diverged; 104 f07 map frame still shows f03/LAYER_UNVERIFIED",
            },
            "pause_return_sequence_captured": [
                "146-g02-book-paused", "148-g02-detail-paused", "150-g02-input-paused",
                "151-g02-input-return-t0.05s..t2.00s", "153-g02-book-return-follow",
                "155-g02-detail-return-follow",
            ],
        },
    },
    "rollback": {
        "host_p3_100_sha256": "f28e1f9162942ae4f7a0b01783f4717f81011a1ff88cc61a13719dc20ed44bb5",
        "host_p3_rc1_sha256": "ddfb70b509e9297831de59ee268ac15bad4837444a198a67f4892d3879b5c79c",
        "download_100_sha256": "f28e1f9162942ae4f7a0b01783f4717f81011a1ff88cc61a13719dc20ed44bb5",
        "download_rc1_sha256": "ddfb70b509e9297831de59ee268ac15bad4837444a198a67f4892d3879b5c79c",
        "download_p4_sha256": "66e7c204d1b921a57dbedc33b9ac66d34df75cd6cc1f84c90ff9f1bba2ca18ba",
        "base_peanuts_archive": {"1.0.0": 268}, "qa_archive": {"1.0.0": 268, "0.8.0-rc1": 268},
    },
    "overall": "Stage 1/2 pass. Both hosts launched P4 .2. Full nine-window marker proof not achieved: Eden 7 marker maps, Peanuts 5 marker-map frames + 7 valid follow states. Do not claim complete dual-end nine-window pass.",
}

EV.mkdir(parents=True, exist_ok=True)
(EV / "device-summary.json").write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
print("updated", EV / "device-summary.json")
