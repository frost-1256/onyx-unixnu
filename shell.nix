{ pkgs ? import <nixpkgs> {} }:

let
  llvm = pkgs.llvmPackages;
  # EDK II CLANGPDB compiles with -Werror and rejects Nix's clang wrapper flags
  # (--gcc-toolchain). Expose unwrapped clang + matching lld-link/llvm-lib/llvm-rc.
  edk2ClangBin = pkgs.runCommand "edk2-clang-bin" {} ''
    mkdir -p $out
    ln -s ${llvm.clang-unwrapped}/bin/clang $out/clang
    ln -s ${llvm.clang-unwrapped}/bin/clang++ $out/clang++
    ln -s ${llvm.lld}/bin/lld-link $out/lld-link
    ln -s ${llvm.lld}/bin/ld.lld $out/ld.lld
    ln -s ${llvm.llvm}/bin/llvm-lib $out/llvm-lib
    ln -s ${llvm.llvm}/bin/llvm-rc $out/llvm-rc
    ln -s ${llvm.llvm}/bin/llvm-ar $out/llvm-ar
    ln -s ${llvm.llvm}/bin/llvm-objcopy $out/llvm-objcopy
  '';
in
pkgs.mkShell {
  name = "onyx-unixnu";
  nativeBuildInputs = with pkgs; [
    # Core build & EDK II BaseTools / CLANGPDB
    gcc
    gnumake
    pkg-config
    cmake
    ninja
    python3
    nasm
    acpica-tools
    dtc
    git
    patch
    mtools
    dosfstools
    # XNU / UniXNU Linux toolchain prerequisites
    flex
    bison
    tcsh
    unifdef
    cpio
    pax
    rsync
    bzip2
    xz
    curl
    wget
    perl
    autoconf
    automake
    libtool
    android-tools
    # Wrapped clang for host builds (LLVM, cctools-port, mig, iig, xnu-host-cc)
    llvm.clang
    llvm.lld
    llvm.llvm
    llvm.libclang
  ];

  buildInputs = with pkgs; [
    libuuid
    libbsd
    openssl
    zlib
    llvm.libclang
    llvm.llvm
  ];

  shellHook = ''
    export CLANG_BIN="${edk2ClangBin}/"
    export CLANGPDB_BIN="${edk2ClangBin}/"
    export LLVM_CONFIG="${llvm.llvm.dev}/bin/llvm-config"
    export HOST_CLANG="${llvm.clang}/bin/clang"
    export HOST_CLANGXX="${llvm.clang}/bin/clang++"
    export HOST_LIBCLANG_DIR="${llvm.libclang.lib}/lib"
    export HOST_LIBCLANG_INC="${llvm.libclang.dev}/include"
    export HOST_CLANG_RESOURCE_DIR="$(${llvm.clang-unwrapped}/bin/clang -print-resource-dir)"
    export HOST_ELF_LD="$(command -v ld)"
    export UNIXNU_TOOLCHAIN="/home/spring/onyx-unixnu/toolchain"
    export PYTHON_COMMAND="python3"
  '';
}
