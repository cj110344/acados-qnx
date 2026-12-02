# QNX SDP 8.0 build host: Ubuntu 24.04 x86_64.
# The QNX Software Center and the SDP host tools are x86_64 Linux binaries; on
# Apple Silicon this image runs under Rosetta (colima --vz-rosetta).
FROM --platform=linux/amd64 ubuntu:24.04

ARG USER_NAME=dev
# Build with the macOS user's IDs (setup.sh passes them) so files written to
# the bind mounts keep the right owner.
ARG USER_UID=501
ARG USER_GID=20

ENV DEBIAN_FRONTEND=noninteractive \
    LANG=C.UTF-8 LC_ALL=C.UTF-8

# openssh-client (ssh-keygen) and qemu-utils (qemu-img) are used by mkqnximage.
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake git python3 python3-venv python3-pip ninja-build \
        openjdk-17-jre-headless \
        libgtk-3-0t64 libxtst6 libxrender1 libxi6 libxrandr2 libnss3 libasound2t64 \
        libcanberra-gtk3-module dbus-x11 \
        unzip zip file xz-utils bzip2 ca-certificates curl wget sudo less vim-tiny \
        procps locales openssh-client qemu-utils \
    && rm -rf /var/lib/apt/lists/*

RUN if ! getent group ${USER_GID} >/dev/null; then groupadd -g ${USER_GID} ${USER_NAME}; fi \
    && useradd -m -u ${USER_UID} -g ${USER_GID} -s /bin/bash ${USER_NAME} \
    && echo "${USER_NAME} ALL=(ALL) NOPASSWD:ALL" > /etc/sudoers.d/${USER_NAME} \
    && chmod 0440 /etc/sudoers.d/${USER_NAME}

USER ${USER_NAME}
WORKDIR /work
CMD ["/bin/bash", "-l"]
