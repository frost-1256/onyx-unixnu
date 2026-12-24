#!/usr/bin/env python3
"""NixOS user-space UniXNU Linux XNU cross-toolchain installer (no root, no /usr/bin writes).

Installs into /home/spring/onyx-unixnu/toolchain (or $UNIXNU_TOOLCHAIN):
  - llvm/bin/clang       (patched LLVM with __builtin_xnu_type_*, AArch64-only)
  - CommandLineTools/usr (cctools-port ld64/libtool/lipo/nm + libmacho/libstuff + mig + xnu-host-cc + shims)
  - XcodeDefault.xctoolchain/usr/bin/iig
  - bin/{lzfse,xcrun,plutil,codesign}
"""
import argparse
import os
import platform
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path('/home/spring/onyx-unixnu')
SHIMS_DIR = ROOT / 'UniXNU/scripts/linux'

LLVM_COMMIT = '58c46bae21181fb4240cf964461bea738d96d50e'
CCTOOLS_PORT_REF = '1030.6.3-ld64-956.6'
LIBDISPATCH_REF = 'swift-6.4.0-RELEASE'
BOOTSTRAP_CMDS_TAG = 'bootstrap_cmds-138'
IIG_PORT_COMMIT = 'ea6d147d668ca15d490da638012243fcd705f30d'
LZFSE_COMMIT = 'e634ca58b4821d9f3d560cdc6df5dec02ffc93fd'

CLT_SHIMS = ('clang', 'clang++', 'cc', 'install', 'gm4')
BIN_SHIMS = ('xcrun', 'plutil', 'codesign')
XNU_BUILTIN_CHECK = '#if __has_builtin(__builtin_xnu_type_summary)\nok\n#endif\n'

HOST_PREFIX_H = '''/* Darwin-isms xnu's SETUP host tools use that glibc does not declare. */
#ifndef _UNIXNU_HOST_PREFIX_H_
#define _UNIXNU_HOST_PREFIX_H_
#include <bsd/unistd.h>
static inline const char *getprogname(void)
{
\textern char *program_invocation_short_name;
\treturn program_invocation_short_name;
}
#endif
'''

COPYFILE_H = '''/* <copyfile.h> for xnu's SETUP/installfile.c */
#ifndef _UNIXNU_COPYFILE_H_
#define _UNIXNU_COPYFILE_H_
#include <unistd.h>
#include <errno.h>
#include <sys/types.h>
typedef void *copyfile_state_t;
#define COPYFILE_DATA (1 << 3)
#define COPYFILE_ALL COPYFILE_DATA
static inline int fcopyfile(int from_fd, int to_fd, copyfile_state_t state, unsigned int flags)
{
\tchar buf[65536];
\tssize_t n;
\t(void)state; (void)flags;
\tif (lseek(from_fd, 0, SEEK_SET) == (off_t)-1 && errno != ESPIPE) return -1;
\twhile ((n = read(from_fd, buf, sizeof(buf))) > 0) {
\t\tssize_t off = 0;
\t\twhile (off < n) {
\t\t\tssize_t w = write(to_fd, buf + off, (size_t)(n - off));
\t\t\tif (w < 0) { if (errno == EINTR) continue; return -1; }
\t\t\toff += w;
\t\t}
\t}
\treturn n < 0 ? -1 : 0;
}
#endif
'''

HOST_CC = '''#!/bin/sh
# xnu's HOST_CC on NixOS Linux (uses wrapped host clang + real ELF ld).
compile_only=0
for a in "$@"; do [ "$a" = "-c" ] && compile_only=1; done
if [ "$compile_only" = 0 ]; then
    set -- "$@" "-L{lib}" -lmacho -lstuff -luuid -lbsd
fi
exec "{clang}" \\
    --ld-path="{elf_ld}" {arch_defs} \\
    -DHAVE_BCMP=1 -DHAVE_BZERO=1 -DHAVE_BCOPY=1 -DHAVE_INDEX=1 -DHAVE_RINDEX=1 \\
    -include "{include}/unixnu-host-prefix.h" \\
    -idirafter "{include}" \\
    -idirafter "{include}/foreign" "$@"
'''


def run(command, cwd=None, env=None, input=None):
    command = [str(p) for p in command]
    print('+ ' + ' '.join(command), flush=True)
    return subprocess.run(
        command, cwd=cwd, env=env, input=input, check=True, text=True,
        stdout=subprocess.PIPE if input is not None else None
    ).stdout


def git_checkout(directory, url, ref):
    if (directory / '.git').is_dir():
        return
    directory.mkdir(parents=True, exist_ok=True)
    run(['git', 'init', '-q', directory])
    run(['git', '-C', directory, 'fetch', '-q', '--depth', '1', url, ref])
    run(['git', '-C', directory, 'checkout', '-q', '--force', 'FETCH_HEAD'])


def has_xnu_builtins(command, env=None):
    out = run([*command, '-E', '-'], env=env, input=XNU_BUILTIN_CHECK)
    return any(line.strip() == 'ok' for line in out.splitlines())


def host_env():
    cc = Path(os.environ['HOST_CLANG'])
    cxx = Path(os.environ['HOST_CLANGXX'])
    llvm_cfg = Path(os.environ['LLVM_CONFIG'])
    libclang_dir = Path(os.environ['HOST_LIBCLANG_DIR'])
    libclang_inc = Path(os.environ['HOST_LIBCLANG_INC'])
    resource = os.environ['HOST_CLANG_RESOURCE_DIR']
    elf_ld = os.environ['HOST_ELF_LD']

    with tempfile.TemporaryDirectory(prefix='unixnu-nix-probe-') as tmp:
        probe = Path(tmp) / 'probe'
        run([cxx, '-x', 'c++', '-', '-o', probe,
             f'-I{libclang_inc}', f'-L{libclang_dir}', f'-Wl,-rpath,{libclang_dir}',
             '-lclang', '-lbsd', '-luuid', '-lssl', '-lz'],
            input='#include <clang-c/Index.h>\n#include <bsd/unistd.h>\n#include <uuid/uuid.h>\n'
                  '#include <openssl/ssl.h>\n#include <zlib.h>\n'
                  'int main() { CXIndex i = clang_createIndex(0, 0); clang_disposeIndex(i); }\n')
        run([probe])

    warn = '-Wno-error=unused-but-set-global'
    ok_warn = subprocess.run(
        [cc, '-Werror=unknown-warning-option', warn, '-x', 'c', '-fsyntax-only', '-'],
        input='', text=True, capture_output=True
    ).returncode == 0

    return argparse.Namespace(
        cc=cc, cxx=cxx, llvm_cfg=llvm_cfg, libclang_dir=libclang_dir,
        libclang_inc=libclang_inc, resource=resource, elf_ld=elf_ld,
        dispatch_cflags=warn if ok_warn else '',
    )


def build_llvm(prefix, work, jobs, host):
    clang = prefix / 'llvm/bin/clang'
    if not clang.exists():
        src = work / 'llvm-project'
        git_checkout(src, 'https://github.com/llvm/llvm-project', LLVM_COMMIT)
        run(['git', '-C', src, 'apply', SHIMS_DIR / 'llvm-xnu-builtin-type.patch'])
        run(['cmake', '-G', 'Ninja', '-S', src / 'llvm', '-B', src / 'build',
             '-DLLVM_ENABLE_PROJECTS=clang', '-DLLVM_TARGETS_TO_BUILD=AArch64',
             '-DCMAKE_BUILD_TYPE=Release', '-DLLVM_ENABLE_ASSERTIONS=ON',
             '-DLLVM_INCLUDE_TESTS=OFF', '-DLLVM_INCLUDE_EXAMPLES=OFF', '-DLLVM_INCLUDE_BENCHMARKS=OFF',
             '-DCLANG_ENABLE_STATIC_ANALYZER=OFF', '-DCLANG_ENABLE_ARCMT=OFF',
             '-DLLVM_PARALLEL_LINK_JOBS=1',
             f'-DCMAKE_C_COMPILER={host.cc}', f'-DCMAKE_CXX_COMPILER={host.cxx}',
             f'-DCMAKE_INSTALL_PREFIX={prefix / "llvm"}'])
        run(['ninja', '-C', src / 'build', f'-j{jobs}', 'install-clang', 'install-clang-resource-headers'])
        shutil.rmtree(src)
    if not has_xnu_builtins([clang, '-target', 'arm64-apple-ios17.0']):
        sys.exit(f'{clang} missing __builtin_xnu_type_summary')
    return clang


def install_shims(prefix, clt, xctoolchain, clang):
    (clt / 'bin').mkdir(parents=True, exist_ok=True)
    (prefix / 'bin').mkdir(parents=True, exist_ok=True)
    for name in CLT_SHIMS:
        dst = clt / 'bin' / name
        shutil.copyfile(SHIMS_DIR / name, dst)
        dst.chmod(0o755)
    for name in BIN_SHIMS:
        dst = prefix / 'bin' / name
        shutil.copyfile(SHIMS_DIR / name, dst)
        dst.chmod(0o755)
    env = dict(
        os.environ,
        PATH=f'{prefix / "bin"}:{os.environ["PATH"]}',
        CROSS_CLANG=str(clang),
        XNU_TOOLCHAIN_BIN=f'{clt / "bin"} {xctoolchain / "bin"}',
    )
    found = run([prefix / 'bin/xcrun', '-find', 'clang'], env=env, input='').strip()
    if found != str(clt / 'bin/clang'):
        sys.exit(f'xcrun -find clang gave {found}')
    if not has_xnu_builtins([prefix / 'bin/xcrun', 'clang'], env):
        sys.exit('xcrun clang missing __builtin_xnu_type_summary')


def build_cctools(clt, include, work, jobs, host):
    if all((clt / p).exists() for p in ('bin/ld', 'lib/libmacho.a', 'lib/libstuff.a')):
        return
    env = dict(os.environ, CC=str(host.cc), CXX=str(host.cxx))
    src = work / 'cctools-port'
    git_checkout(src, 'https://github.com/tpoechtrager/cctools-port.git', CCTOOLS_PORT_REF)
    dispatch_prefix = clt / 'libdispatch'
    if not (dispatch_prefix / 'lib/libdispatch.so').exists():
        dispatch = work / 'swift-corelibs-libdispatch'
        git_checkout(dispatch, 'https://github.com/swiftlang/swift-corelibs-libdispatch.git', LIBDISPATCH_REF)
        run(['cmake', '-G', 'Ninja', '-S', dispatch, '-B', dispatch / 'build',
             '-DCMAKE_BUILD_TYPE=Release', f'-DCMAKE_C_FLAGS={host.dispatch_cflags}',
             f'-DCMAKE_INSTALL_PREFIX={dispatch_prefix}', '-DCMAKE_INSTALL_LIBDIR=lib'], env=env)
        run(['ninja', '-C', dispatch / 'build', f'-j{jobs}'], env=env)
        run(['ninja', '-C', dispatch / 'build', 'install'], env=env)
    tree = src / 'cctools'
    run(['./configure', f'--prefix={clt}', '--target=arm64-apple-darwin', '--program-prefix=',
         '--disable-lto-support', f'--with-libdispatch={dispatch_prefix}',
         f'--with-libblocksruntime={dispatch_prefix}'], cwd=tree, env=env)
    run(['make', f'-j{jobs}', 'PROGRAM_PREFIX='], cwd=tree, env=env)
    run(['make', 'install', 'PROGRAM_PREFIX='], cwd=tree, env=env)
    include.mkdir(parents=True, exist_ok=True)
    shutil.copytree(tree / 'include', include, dirs_exist_ok=True)
    (clt / 'lib').mkdir(exist_ok=True)
    for name in ('libmacho/.libs/libmacho.a', 'libstuff/.libs/libstuff.a'):
        shutil.copy2(tree / name, clt / 'lib')


def build_mig(clt, include, work, host):
    if (clt / 'libexec/migcom').exists():
        return
    src = work / 'bootstrap_cmds'
    git_checkout(src, 'https://github.com/apple-oss-distributions/bootstrap_cmds.git', BOOTSTRAP_CMDS_TAG)
    tproj = src / 'migcom.tproj'
    run(['bison', '-y', '-d', 'parser.y'], cwd=tproj)
    run(['flex', '-o', 'lexxer.c', 'lexxer.l'], cwd=tproj)
    sources = ['error.c', 'global.c', 'header.c', 'lexxer.c', 'y.tab.c', 'routine.c', 'server.c',
               'statement.c', 'string.c', 'type.c', 'user.c', 'utils.c', 'mig.c']
    arch = ['-D__arm64__=1'] if platform.machine() == 'aarch64' else []
    (clt / 'libexec').mkdir(parents=True, exist_ok=True)
    run([host.cc, *arch, '-Ulinux', f'-DMIG_VERSION="{BOOTSTRAP_CMDS_TAG}"',
         '-DHAVE_BCMP=1', '-DHAVE_BZERO=1', '-DHAVE_BCOPY=1', '-DHAVE_INDEX=1', '-DHAVE_RINDEX=1',
         '-idirafter', include / 'foreign', '-o', clt / 'libexec/migcom', *sources], cwd=tproj)
    shutil.copyfile(tproj / 'mig.sh', clt / 'bin/mig')
    (clt / 'bin/mig').chmod(0o755)


def build_iig(xctoolchain, work, host):
    if (xctoolchain / 'bin/iig').exists():
        return
    src = work / 'iig-port'
    git_checkout(src, 'https://github.com/Nyktis/iig-port', IIG_PORT_COMMIT)
    run(['patch', '-d', src, '-p1', '--batch', '--forward', '-i', SHIMS_DIR / 'iig-port-darwin-target.patch'])
    flags = shlex.split(run([host.llvm_cfg, '--cxxflags', '--ldflags'], input=''))
    (xctoolchain / 'bin').mkdir(parents=True, exist_ok=True)
    run([host.cxx, *flags, f'-I{host.libclang_inc}', f'-L{host.libclang_dir}', '-std=c++17',
         f'-DUNIXNU_CLANG_RESOURCE_DIR="{host.resource}"', src / 'iig.cpp',
         f'-Wl,-rpath,{host.libclang_dir}', '-lclang', '-ldl', '-o', xctoolchain / 'bin/iig'])


def install_host_cc(clt, include, host):
    include.mkdir(parents=True, exist_ok=True)
    (include / 'unixnu-host-prefix.h').write_text(HOST_PREFIX_H)
    (include / 'copyfile.h').write_text(COPYFILE_H)
    arch = '-D__arm64__ -fsigned-char' if platform.machine() == 'aarch64' else ''
    wrapper = clt / 'bin/xnu-host-cc'
    wrapper.write_text(HOST_CC.format(
        clang=host.cc, elf_ld=host.elf_ld, arch_defs=arch, include=include, lib=clt / 'lib'
    ))
    wrapper.chmod(0o755)


def build_lzfse(prefix, work, host):
    if (prefix / 'bin/lzfse').exists():
        return
    src = work / 'lzfse'
    git_checkout(src, 'https://github.com/lzfse/lzfse', LZFSE_COMMIT)
    run(['make', '-C', src, 'install', f'INSTALL_PREFIX={prefix}', f'CC={host.cc}'])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--prefix', default=os.environ.get('UNIXNU_TOOLCHAIN', str(ROOT / 'toolchain')))
    parser.add_argument('-j', '--jobs', type=int, default=os.cpu_count() or 8)
    args = parser.parse_args()

    host = host_env()
    if args.check:
        print(f'NixOS host probe OK: {host.cc}, libclang={host.libclang_dir}, resource={host.resource}')
        return

    prefix = Path(args.prefix).resolve()
    clt = prefix / 'CommandLineTools/usr'
    xctoolchain = prefix / 'XcodeDefault.xctoolchain/usr'
    include = clt.parent / 'SDKs/MacOSX.sdk/usr/include'
    work = ROOT / '.cache/toolchain-work'
    work.mkdir(parents=True, exist_ok=True)
    prefix.mkdir(parents=True, exist_ok=True)

    # Fast tools first so any issue surfaces in seconds, then LLVM
    build_lzfse(prefix, work, host)
    build_cctools(clt, include, work, args.jobs, host)
    build_mig(clt, include, work, host)
    build_iig(xctoolchain, work, host)
    install_host_cc(clt, include, host)
    clang = build_llvm(prefix, work, args.jobs, host)
    install_shims(prefix, clt, xctoolchain, clang)

    print(f'NixOS user-space UniXNU toolchain READY in {prefix}')


if __name__ == '__main__':
    main()
