FROM ubuntu:26.10

ENV CC=gcc-16 CXX=g++-16 DEBIAN_FRONTEND=noninteractive

COPY linux-deps.sh /tmp/linux-deps.sh
RUN bash /tmp/linux-deps.sh && \
    apt-get install -y --no-install-recommends \
      ccache clang-format dbus doctest-dev fontconfig fonts-noto-core fonts-noto-cjk gh python3 && \
    rm -rf /var/lib/apt/lists/* /tmp/linux-deps.sh && \
    fc-cache -f && \
    git config --system --add safe.directory '*'
