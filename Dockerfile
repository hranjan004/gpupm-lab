FROM debian:bookworm-slim@sha256:7ff6ba31527b9e336162fa061746c366c4b2032f4d2cff2078bea43f78efe3f8
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential linux-image-6.1.0-54-arm64=6.1.190-1 linux-headers-6.1.0-54-arm64=6.1.190-1 busybox-static cpio python3 ca-certificates \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
CMD ["sh", "scripts/build-guest.sh"]
