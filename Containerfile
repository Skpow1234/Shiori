# Linux build/test image for Shiori (Podman or Docker compatible)
FROM docker.io/library/gcc:15

RUN apt-get update \
 && apt-get install -y --no-install-recommends cmake ninja-build gdb \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /work/Shiori
CMD ["bash"]
