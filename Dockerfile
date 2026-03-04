FROM debian:bookworm-slim

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update

RUN apt-get install -y --no-install-recommends build-essential
RUN apt-get install -y --no-install-recommends cmake
RUN apt-get install -y --no-install-recommends ninja-build
RUN apt-get install -y --no-install-recommends python3
RUN apt-get install -y --no-install-recommends perl
RUN apt-get install -y --no-install-recommends pkg-config
RUN apt-get install -y --no-install-recommends git
RUN apt-get install -y --no-install-recommends wget
RUN apt-get install -y --no-install-recommends unzip
RUN apt-get install -y --no-install-recommends curl
RUN apt-get install -y --no-install-recommends gnupg
RUN apt-get install -y --no-install-recommends ca-certificates
RUN apt-get install -y --no-install-recommends lsb-release
RUN apt-get install -y --no-install-recommends zlib1g-dev
RUN apt-get install -y --no-install-recommends libzstd-dev
RUN apt-get install -y --no-install-recommends libc-ares-dev
RUN apt-get install -y --no-install-recommends libssl-dev
RUN apt-get install -y --no-install-recommends libpsl-dev
RUN apt-get install -y --no-install-recommends libidn2-dev
RUN apt-get install -y --no-install-recommends libbrotli-dev
RUN apt-get install -y --no-install-recommends libnghttp2-dev
RUN apt-get install -y --no-install-recommends libldap2-dev
RUN apt-get install -y --no-install-recommends libkrb5-dev
RUN apt-get install -y --no-install-recommends libssh2-1-dev
RUN apt-get install -y --no-install-recommends openssh-client
RUN apt-get install -y --no-install-recommends openssh-server
RUN apt-get install -y --no-install-recommends openssh-sftp-server
RUN apt-get install -y --no-install-recommends groff-base
RUN apt-get install -y --no-install-recommends file
RUN apt-get install -y --no-install-recommends clang-19
RUN apt-get install -y --no-install-recommends lld-19
RUN apt-get install -y --no-install-recommends llvm-19
RUN apt-get install -y --no-install-recommends llvm-19-dev
RUN apt-get install -y --no-install-recommends llvm-19-tools
RUN apt-get install -y --no-install-recommends libclang-rt-19-dev
RUN apt-get install -y --no-install-recommends clang-format-19
RUN apt-get install -y --no-install-recommends shellcheck
RUN apt-get install -y --no-install-recommends hyperfine

RUN ln -sf /usr/bin/clang-19 /usr/bin/clang
RUN ln -sf /usr/bin/clang++-19 /usr/bin/clang++
RUN if [ -x /usr/bin/ld.lld-19 ]; then ln -sf /usr/bin/ld.lld-19 /usr/bin/ld.lld; fi

# RUN useradd tien0246

# USER tien0246

RUN rm -rf /var/lib/apt/lists/* || true

RUN printf "\n# colors\nalias ls='ls --color=auto'\nalias ll='ls -alF --color=auto'\nPS1='\\[\\e[01;32m\\]\\u@\\h\\[\\e[00m\\]:\\[\\e[01;34m\\]\\w\\[\\e[00m\\]\\$ '\n" >> /etc/bash.bashrc

WORKDIR /ollmerge
