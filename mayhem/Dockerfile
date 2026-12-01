# syntax=docker/dockerfile:1.7
# Commit image for mangos-tbc (savantenvs). Build from the repo root:
#   DOCKER_BUILDKIT=1 docker build -f mayhem/Dockerfile --build-arg COMMIT=$(git rev-parse HEAD) -t mangos-tbc .
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
ARG SOURCE_DATE_EPOCH
ARG SANITIZER_FLAGS
ARG COVERAGE_FLAGS=
ARG MAYHEM_JOBS=

# Upstream's CMake needs boost (program_options thread regex serialization filesystem), OpenSSL (in base),
# SQLite (realmd built with -DSQLITE=ON instead of a MySQL client) and bzip2 for the extractor libs.
USER root
RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
    apt-get update && apt-get install -yq --no-install-recommends \
      libboost-program-options-dev libboost-thread-dev libboost-regex-dev libboost-serialization-dev \
      libboost-filesystem-dev libboost-system-dev libsqlite3-dev libbz2-dev \
 && rm -rf /var/lib/apt/lists/*

# dep/src/CMakeLists.txt FetchContent-clones zlib v1.3.2 when the system zlib is older (Debian ships 1.3.1).
# Cache that source so build.sh can point FETCHCONTENT_SOURCE_DIR_ZLIB at it and build offline (SPEC §6.2 item 19).
ARG ZLIB_VER=1.3.2
ARG ZLIB_SHA256=bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16
RUN d=/opt/toolchains/deps/zlib-${ZLIB_VER} && mkdir -p "$d/src" \
 && curl -fsSL -o /tmp/zlib.tgz https://github.com/madler/zlib/releases/download/v${ZLIB_VER}/zlib-${ZLIB_VER}.tar.gz \
 && echo "${ZLIB_SHA256}  /tmp/zlib.tgz" | sha256sum -c - \
 && tar -xzf /tmp/zlib.tgz --strip-components=1 -C "$d/src" && rm -f /tmp/zlib.tgz && chmod -R a+rX,go-w "$d"

USER mayhem
WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi

RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
