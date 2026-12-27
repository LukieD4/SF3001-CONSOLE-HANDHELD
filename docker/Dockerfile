# Build environment for SF3000 (MIPS32r2 little-endian, hard float)
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential file git python3 pkg-config ca-certificates qemu-user-static perl gawk bc rsync xz-utils gdb-multiarch \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /work
