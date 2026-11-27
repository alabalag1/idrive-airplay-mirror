#!/usr/bin/env python3
"""Turn a configured OpenSSL tree into a Windows batch file that builds libcrypto.a for QNX 6.5 with qcc.

Run where Perl is available (Mac/Linux, or Windows with Strawberry Perl), inside the OpenSSL 3.5 source tree:
  ./Configure linux-armv4 no-asm no-shared no-async no-tests no-apps no-afalgeng
  make build_generated
  grep -E '^[A-Za-z0-9_./-]+\\.(c|h): [A-Za-z0-9_./-]+\\.in( |$)' Makefile | cut -d: -f1 | sort -u | xargs make
  make crypto/buildinf.h
  python3 <this file> C:\\path\\to\\openssl-tree-on-windows
Writes ossl_build.bat (compiles every libcrypto object that's missing) and ossl_objs.lst (for
`ntoarmv7-ar rcs libcrypto.a @ossl_objs.lst`) into the current directory.
"""
import re
import sys

win_dir = sys.argv[1] if len(sys.argv) > 1 else r"C:\ossl"
mk = open("Makefile").read().split("\n")

objs, grab = [], False
for line in mk:
    if line.startswith("libcrypto.a:"):
        grab = True
    if grab:
        objs += [t for t in line.replace("\\", " ").split() if t.endswith(".o")]
        if not line.rstrip().endswith("\\"):
            break

rules = {}
for i, line in enumerate(mk):
    m = re.match(r"^(\S+\.o): (\S+\.c)\b", line)
    if m:
        rules[m.group(1)] = (m.group(2), re.findall(r"-I\S+", mk[i + 1]), re.findall(r"-D\S+", mk[i + 1]))

base = ("-Vgcc_ntoarmv7le -c -O2 -Wc,-std=gnu99 -D_QNX_SOURCE -march=armv7-a -mfpu=vfpv3 -mfloat-abi=softfp "
        "-DOPENSSL_USE_NODELETE -DOPENSSL_BUILDING_OPENSSL -DNDEBUG "
        '-DOPENSSLDIR=\\"/etc/ssl\\" -DENGINESDIR=\\"/usr/lib/engines\\" -DMODULESDIR=\\"/usr/lib/ossl-modules\\"')
w = lambda p: p.replace("/", "\\")
out = ["@echo off", r"call C:\QNX650\qnx650-env.bat >nul 2>&1", f"cd /d {win_dir}",
       "if exist build.log del build.log", "set BAD=0"]
for o in objs:
    src, incs, defs = rules[o]
    out.append(f"if not exist {w(o)} qcc {base} {' '.join(incs)} {' '.join(defs)} -o {w(o)} {w(src)} >cc.txt 2>&1 "
               f"|| (echo FAIL {src}>>build.log & type cc.txt>>build.log & set /a BAD+=1)")
out.append("echo %BAD% failed>>build.log")
open("ossl_build.bat", "w", newline="\r\n").write("\n".join(out) + "\n")
open("ossl_objs.lst", "w", newline="\r\n").write("\n".join(objs) + "\n")
print(f"{len(objs)} objects -> ossl_build.bat, ossl_objs.lst")
