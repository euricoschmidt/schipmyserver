# schipmyserver
# Copyright (c) 1988 Eurico Schmidt <euricoalvesschmidt@gmail.com>
# All rights reserved.
#
# PROPRIETARY AND CONFIDENTIAL:
# This software and associated documentation are the proprietary property of
# Eurico Schmidt. Unauthorized copying, reverse engineering, decompilation,
# distribution, or public display of this file or compiled binaries, via any
# medium, is strictly prohibited without prior written permission.
#
# Provided under the terms of the Evaluation & Commercial License.
# See LICENSE in the repository root for details.

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root=Path(tempfile.mkdtemp(prefix='schip-queue-deb-'))
root.chmod(0o755)
name=sys.argv[4] if len(sys.argv)>4 else 'schipmyserver-queue-bench'
prefix=root/'opt'/name/'usr'
(prefix/'sbin').mkdir(parents=True)
shutil.copy2(sys.argv[1],prefix/'sbin/schipmyserverd')
shutil.copytree(sys.argv[2],prefix/'lib/schipmyserver')
(root/'DEBIAN').mkdir()
(root/'DEBIAN/control').write_text('''Package: schipmyserver-queue-bench
Version: 0.3.85+queue3
Section: database
Priority: optional
Architecture: amd64
Maintainer: SchipDB <root@localhost>
Depends: libc6 (>= 2.39), libssl3 | libssl3t64, zlib1g
Description: Isolated queue optimization validation build
 Installs only under /opt/schipmyserver-queue-bench, without services or scripts.
 Uses the same private runtime libraries as the measured production package.
'''.replace('schipmyserver-queue-bench',name))
subprocess.run(['dpkg-deb','--root-owner-group','--build',str(root),sys.argv[3]],check=True)
