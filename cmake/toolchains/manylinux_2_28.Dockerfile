# Pinned manylinux_2_28 build image for Phase 9 P9.6 (Linux distro packaging).
#
# Base: manylinux_2_28_x86_64 (AlmaLinux 8, glibc 2.28, GCC 14 toolset),
# pinned to the same dated tag recorded in documents/platforms.md. The extra
# packages add Ninja, CPack's DEB/RPM tools, AppImage's squashfs tool, AppStream
# validation, and the SDL3 Wayland/X11/OpenGL/Vulkan development headers used
# for the full Linux release build.
#
# Build (from the repository root, no context needed):
#   docker build -t voyabon-manylinux_2_28:2026.12.11-1 \
#       - < cmake/toolchains/manylinux_2_28.Dockerfile
FROM quay.io/pypa/manylinux_2_28_x86_64:2026.12.11-1

# Use direct repository endpoints. The image's mirrorlist/metalink hosts are
# slow or unreachable from some CI networks; the direct AlmaLinux/EPEL mirrors
# serve the same AlmaLinux 8 repositories. Rackspace's EPEL mirror is used
# because mirrors.kernel.org timed out from hosted runners during P9.6 runs.
RUN sed -i -E \
        -e 's|^mirrorlist=.*|# mirrorlist disabled: direct baseurl below|' \
        -e 's|^# ?baseurl=https://repo\.almalinux\.org/almalinux/\$releasever/([^/]+)/\$basearch/os/?$|baseurl=https://repo.almalinux.org/almalinux/$releasever/\1/$basearch/os/|' \
        /etc/yum.repos.d/almalinux.repo /etc/yum.repos.d/almalinux-powertools.repo \
    && sed -i -E \
        -e 's|^metalink=.*|# metalink disabled: direct baseurl below|' \
        -e 's|^# ?baseurl=https://download\.example/pub/epel/8/Everything/\$basearch|baseurl=https://mirror.rackspace.com/epel/8/Everything/x86_64|' \
        /etc/yum.repos.d/epel.repo

RUN dnf install -y --setopt=install_weak_deps=False --setopt=retries=5 --setopt=timeout=60 \
        ninja-build \
        rpm-build \
        squashfs-tools \
        dpkg \
        dpkg-dev \
        fakeroot \
        desktop-file-utils \
        appstream \
        file \
        libX11-devel \
        libXext-devel \
        libXrandr-devel \
        libXcursor-devel \
        libXfixes-devel \
        libXi-devel \
        libXtst-devel \
        libXScrnSaver-devel \
        wayland-devel \
        wayland-protocols-devel \
        libxkbcommon-devel \
        mesa-libGL-devel \
        mesa-libEGL-devel \
        vulkan-devel \
    && dnf clean all
