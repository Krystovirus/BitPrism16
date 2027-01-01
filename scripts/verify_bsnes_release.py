#!/usr/bin/env python3
"""Check an actual bsnes ELF (or APK) for the open replacement and fingerprints
of legacy firmware/tables. No proprietary bytes are included or fetched.
This verifies exact byte sequences; not a legal or exhaustive content verdict."""
import argparse, hashlib, zipfile
from pathlib import Path
LEGACY = [('Nintendo SPC700 IPL', 64, 0, '135faeb23e6c34c4f1ae5f178dd3a5ba029fed882287014b14ce7e64e2334e9f', 'c95f88b299030d5afa55b1031e2b5ef2dff650c4b4e6bb6f8b1359436521278f'), ('ICD::SGB1BootROM', 256, 35, 'c3a7a4fb75f70a3f91bd5dbcc0d4e897be754c12ee8b1d0dd62e53ebbbf9b6d8', '0e4ddff32fc9d1eeaae812a157dd246459b00c9e14f2f61751f661f32361e360'), ('ICD::SGB2BootROM', 256, 35, 'c3a7a4fb75f70a3f91bd5dbcc0d4e897be754c12ee8b1d0dd62e53ebbbf9b6d8', 'fd243c4fb27008986316ce3df29e9cfbcdc0cd52704970555a8bb76edbec3988'), ('HitachiDSP::staticDataROM', 3072, 799, 'efe17a8fb6bc29e2eec78821ebabebebf40ea3336a6004042c46a024515d7a7b', 'ae8d4d1961b93421ff00b3caa1d0f0ce7783e749772a3369c36b3dbf0d37ef18'), ('ST0010::sin_table', 512, 1, '0c54a6a653a5214b7f40f3ff15f0869397922fce8b8aa9046b4288607ab842fd', '6d2ba23544635bf4154c881a51a7bb7afc97b54daa2e1584fb5f55ac01cd8938'), ('ST0010::mode7_scale', 352, 0, 'd62c2d49c7c6e1442665a2c6c260bbdf02d39d1920b024964e285acdd82c393b', '24a86afecd9ebb22204995eb189018fc46f825de9f4f5cb420435d3cdcd635a5'), ('ST0010::arctan', 1024, 127, '561f050b421030a6e12e3d13bcd4f1694bad0dd3ec46da976c19c6753470f4c5', '57d6a97e798a713b3092befc6e4d28c2aa2ca68c533aa7482524285c1a06f7c7'), ('Dsp1::SinTable', 512, 1, 'd9e1d8bf340a7464c7579c4e65fa2f6c396c2a41012d117726bb74e99a7c389e', '5eafc35377a312008de6672f2b76ee7615a8becedd1676e21e50b3c64be72e43'), ('Dsp1::MulTable', 512, 312, '5205876c92f4be9ec754dae12c04d41ad64c1f64d7c80c95180b30b5b4858de4', '7c1ebb1fe645529b4a2b2bf830217c44c07f0093a6d2b14567bdb843c9d34b90'), ('Dsp1::DataRom', 2048, 457, '6772fd21826096d9f76deeaba3cbdb34c0539ca6e578fefa5807c6aff149f312', '8e40cf2adb4eb61ca834775e0bb00140ba16e9161b7617db4fccb967b0e789cb'), ('Cx4::immediate_data', 48, 23, '60483dd4e44b043378dc30153f17e0bf9d1794feb52443bf21f30b3424f658e1', '4addfd96d8611afe32ebac2c72db9dc7ed5eceff30f49bddab37136485c13c9d'), ('Cx4::wave_data', 80, 0, '233cac3ebffa2a5ffbb679f1395e23638c1f226c377f0558723f4fc2e3df95d8', '7ae57201960fa77d80a6142302bc4671f721ac72b56efbd9f6e71d27cdb3cd6f'), ('Cx4::sin_table', 1024, 514, '1d8b1d3ec2490552c1621c896ca9a301b2bc1435b5d6616fd1c18bf0ca11854a', 'ecafffd63c728765844c7e7c55aaefeb028b26dcfe3dcaed4b3c28d65c0103db'), ('Cx4::SinTable', 1024, 1, 'e80836cebc562dbd07e4bf0c5688bdec14f649def7ef79f818ffb804a08c226f', 'e6e2d395dba7391e1ecec1d8f22af307d2cb452feed3d18586c270c48ef15558'), ('Cx4::CosTable', 1024, 92, 'c316f27b9da6f5605ec8ae4635828a555022d0bcf406d6a0db0346bc41efc0df', '02f2397a8d9b8c4651c86597695a0a7cc42b0aedc004de708c4618cdf09a88e0')]
CLEAN = (64, 0, '135faeb23e6c34c4f1ae5f178dd3a5ba029fed882287014b14ce7e64e2334e9f', '5cf94bbc7f9fdabd417761f66715258a00cd59015fa602d360deca1d5a91c2c2')
def verify(raw):
    assert raw.startswith(b"\x7fELF"),"not an ELF"
    anchors={}
    for name,length,offset,anchor,full in LEGACY+[("clean",*CLEAN)]:
        anchors.setdefault(bytes.fromhex(anchor),[]).append((name,length,offset,bytes.fromhex(full)))
    seen=set()
    for i in range(len(raw)-15):
        for name,n,k,full in anchors.get(hashlib.sha256(raw[i:i+16]).digest(),()):
            start=i-k
            if start>=0 and hashlib.sha256(raw[start:start+n]).digest()==full: seen.add(name)
    if seen!={"clean"}: raise SystemExit(f"unexpected firmware fingerprint set: {sorted(seen)}")
    print(f"PASS: MIT IPL present; {len(LEGACY)} known legacy full sequences absent")
if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("input",type=Path);path=parser.parse_args().input
    if zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as archive: raw=archive.read("lib/arm64-v8a/libbsnes_hd_plugin.so")
    else: raw=path.read_bytes()
    verify(raw)
