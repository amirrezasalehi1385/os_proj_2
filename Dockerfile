FROM docker.arvancloud.ir/library/ubuntu:24.04

# Build tools only: the student's working directory is mounted at runtime.
RUN apt-get update \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
       build-essential python3 gdb valgrind procps time git ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace
CMD ["/bin/bash"]
