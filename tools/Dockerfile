FROM skylyrac/blocksds:slim-latest

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        desmume \
        imagemagick \
        libsox-fmt-all \
        scrot \
        sox \
        xdotool \
        xvfb \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
