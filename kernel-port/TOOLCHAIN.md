# Reproducibility and cross toolchain

The native V6-lowram kernel was compiled using GNU arm-none-eabi GCC
13.2.1 (Ubuntu package `15:13.2.rel1-2`) and GNU binutils 2.42
(`2.42-1ubuntu1+23`). Both were downloaded from the Ubuntu archive
and verified by SHA-256. They are ordinary open-source tools, not
modified compilers. No vendor IDE or CPU emulator is required to build.

| Package | Version/source archive | SHA-256 |
| --- | --- | --- |
| GCC | [gcc-arm-none-eabi_13.2.rel1-2_amd64.deb](https://archive.ubuntu.com/ubuntu/pool/universe/g/gcc-arm-none-eabi/gcc-arm-none-eabi_13.2.rel1-2_amd64.deb) | `519a5d0e5292a4b4861f69ae96e8918149bfd1646072ca53451ccfb8c5a91948` |
| binutils | [binutils-arm-none-eabi_2.42-1ubuntu1+23_amd64.deb](https://archive.ubuntu.com/ubuntu/pool/universe/b/binutils-arm-none-eabi/binutils-arm-none-eabi_2.42-1ubuntu1+23_amd64.deb) | `2aab2d6a7e4c21ce33462f8b52b972e2a8e4597e79b5add5502e2d1f3e543472` |

The toolchain binaries are not redistributed here. A standard installed
ARM bare-metal GCC/LD toolchain works with the scripts; to reproduce the
tested build use the pinned versions and set `CROSS_COMPILE` to the prefix
ending in `arm-none-eabi-`. Downloading and verifying the packages and
then using `dpkg-deb -x` into a private POSIX directory is one way to use
this specific toolchain without installing it system-wide.

The Cortex-M0+ profile uses the native `thumb/v6-m/nofp/libgcc.a` multilib's
Thumb-1 case dispatch helpers, selected by GCC; no ARM-state or Thumb-2
helpers may enter the final kernel. GCC's runtime library is covered by
its applicable GPL and GCC Runtime Library Exception. Original Ubuntu
package license notices are in `licenses/`; GCC and binutils source are
available from their official upstream project and Ubuntu source packages.

Host prerequisites used by this port: Linux with GNU make, a working
host C compiler, GNU patch/tar/xz, bc, Python 3.11+, and SHA-256 utilities.
The board packager also needs a Device Tree Compiler. The source/build
directory must be case-sensitive and support normal POSIX symlinks and
file modes (ext4 or equivalent); exFAT alone is not suitable for the
Linux source tree. The scripts do not install packages, mount drives,
flash a target, or access serial ports. If using unusual tool versions,
a successful rebuild is not guaranteed; compare its actual ELF, XIP
and UF2 checks rather than relying on a version label.
