#!/usr/bin/env python3
"""Prepare an isolated Mesa source tree and cross file for the guest CPU ICD."""
from pathlib import Path
import hashlib
import os
import shutil
import subprocess as sp
import sys

rev = '3d8cf514edb55209111fbda3dbc6d6cb48717af0'
here = Path(__file__).resolve().parent
b, sysroot, mesa, a, extra = (Path(arg).resolve(strict=True) for arg in sys.argv[1:])
m = b / 'mesa'
llvm = a / 'llvm21'
cfg = os.environ.get('LLVM_CONFIG', 'llvm-config')
version = sp.check_output([cfg, '--version'], text=True).strip()
if version != '21.1.8':
    sys.exit('Expected llvm-config 21.1.8, found ' + version)


def only(pattern, base):
    files = list(base.glob(pattern))
    if len(files) != 1:
        sys.exit(f'Expected one {pattern} in {base}, got {files}')
    return files[0]


def checked(path):
    if not path.is_file():
        sys.exit(f'No such file: {path}')
    return str(path)


patch = here / 'lavapipe.patch'
key = hashlib.sha256(patch.read_bytes() + rev.encode()).hexdigest()
mark = m / '.msh-patched'
if not m.exists():
    m.mkdir()
    with sp.Popen(['git', '-C', mesa, 'archive', rev], stdout=sp.PIPE) as p:
        sp.run(['tar', 'xf', '-', '-C', m], stdin=p.stdout, check=True)
        if p.wait():
            sys.exit('Failed to export Mesa ' + rev)
    sp.run(['patch', '-p1', '--fuzz=0', '--batch', '-i', patch], cwd=m, check=True)
    mark.write_text(key)
elif not mark.exists() or mark.read_text() != key:
    sys.exit('The existing Mesa tree is incomplete or stale. Select a new LVP_BUILD.')

shutil.copyfile(here / 'lvp_unwind.c', m / 'src/gallium/targets/lavapipe/lvp_unwind.c')
# Host llvm-config knows the transitive component order. Do not link the
# host's native X86 target or Polly into an AArch64-only guest build.
components = ('bitwriter engine mcdisassembler core executionengine scalaropts '
              'transformutils instcombine aarch64 mcjit coroutines lto').split()
flags = sp.check_output([cfg, '--link-static', '--libs', *components], text=True).split()
args = [x for x in flags if not x.startswith(('-lLLVMX86', '-lPolly'))]
for arg in args:
    if not arg.startswith('-lLLVM'):
        sys.exit('Unexpected LLVM link flag: ' + arg)
    checked(llvm / 'lib' / ('lib' + arg[2:] + '.a'))
sub = m / 'subprojects/llvm'
sub.mkdir(parents=True, exist_ok=True)
includes = ['-isystem', str(llvm / 'include'), '-D_GNU_SOURCE', '-D__STDC_CONSTANT_MACROS',
            '-D__STDC_FORMAT_MACROS', '-D__STDC_LIMIT_MACROS']
links = ['-L' + str(llvm / 'lib'), *args]
(sub / 'meson.build').write_text(f"""project('llvm', ['cpp'], version: '{version}')
has_rtti = true
dep_llvm = declare_dependency(version: '{version}', compile_args: {includes}, link_args: {links})
""")

# Only expose musl's empty .a compatibility archives to the linker. The
# dynamic libc must come from Droidmony's sysroot, never from the host.
compat = b / 'lib'
compat.mkdir(exist_ok=True)
for name in ('libdl.a', 'libpthread.a'):
    shutil.copyfile(checked(a / name), compat / name)
cxx = only('include/c++/*', sysroot)
arch = only('*/bits/c++config.h', cxx).parents[1]
c = ['-nostdinc', '-isystem', str(sysroot / 'cl'), '-isystem', str(sysroot / 'include'),
     '-D_GNU_SOURCE', '-DMSH_OHOS', '-DMSH_SOFTWARE', '-mno-outline-atomics', '-Wno-everything']
cpp = ['-nostdinc++', '-isystem', str(cxx), '-isystem', str(arch), *c]
static = [extra / 'libunwind.a', a / 'libstdc++.a', a / 'libffi.a', a / 'libxml2.a',
          extra / 'liblzma.a', a / 'libz.a', a / 'libzstd.a', only('gcc/*/*/libgcc.a', a)]
ld = ['-nostdlib', '-fuse-ld=lld', '-L' + str(sysroot / 'lib'), *map(checked, static),
      '-L' + str(compat), '-Wl,-Bsymbolic', '-Wl,--defsym=__dso_handle=__ehdr_start',
      '-lc', '-Wl,-z,max-page-size=16384', '-Wl,--build-id=sha1', '-Wl,--undefined-version']
(b / 'cross.ini').write_text(f"""[binaries]
c = ['clang', '-target', 'aarch64-linux-musl']
cpp = ['clang++', '-target', 'aarch64-linux-musl']
ar = 'llvm-ar'
strip = 'llvm-strip'
pkg-config = 'pkg-config'
[built-in options]
c_args = {c}
cpp_args = {cpp}
c_link_args = {ld}
cpp_link_args = {ld}
[properties]
pkg_config_libdir = ['{b}/drm/lib/pkgconfig']
[host_machine]
system = 'linux'
cpu_family = 'aarch64'
cpu = 'armv8'
endian = 'little'
""")
