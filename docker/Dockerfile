# Krita Studio build container.
#
# Ubuntu 22.04, like KDE's own Android CI image (krita-android-sdk36-2204),
# with the SDK/NDK installed by the same scripts/setup-toolchain.sh that CI
# uses. For building on your own Linux machine; CI runs the same scripts
# directly on GitHub's ubuntu-22.04 runner.
#
#   docker build -t krita-studio-toolchain -f docker/Dockerfile .
#   scripts/local-build.sh            # prepare + build inside the container
FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive \
    ANDROID_SDK_ROOT=/opt/android-sdk \
    LANG=C.UTF-8

# Krita's prebuilt Qt host tools need a GCC 13+ libstdc++ (found by Nanquim's
# CI on the same base), hence the toolchain PPA.
RUN apt-get update && apt-get install -y --no-install-recommends \
        software-properties-common gpg-agent ca-certificates curl unzip git \
    && add-apt-repository -y ppa:ubuntu-toolchain-r/test \
    && apt-get update && apt-get install -y --no-install-recommends \
        libstdc++6 openjdk-17-jdk-headless python3 python3-venv python3-pip \
        build-essential ninja-build ccache gettext patchelf file xz-utils \
        pkg-config bison flex \
    && rm -rf /var/lib/apt/lists/*

# A CMake newer than 22.04's 3.22.
RUN python3 -m pip install --no-cache-dir "cmake>=3.28,<4"

COPY KRITA_REF DEPS_REF studio.env /opt/studio/
COPY scripts/ /opt/studio/scripts/
RUN bash /opt/studio/scripts/setup-toolchain.sh

ENV JAVA_HOME=/usr/lib/jvm/java-17-openjdk-amd64
WORKDIR /work
