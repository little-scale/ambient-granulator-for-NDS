#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "$0")/.." && pwd)"
artifact_dir="$project_dir/build/headless-test"
mkdir -p "$artifact_dir"
rm -f "$artifact_dir/audio.raw"
trap 'rm -f "$artifact_dir/audio.raw"' EXIT

docker run --rm \
    --volume "$project_dir:/work" \
    --workdir /work \
    nds-locked-dev:latest \
    bash -lc '
        set -euo pipefail
        scripts/prepare-sample.sh
        make
        export DISPLAY=:98
        export ALSA_CONFIG_PATH=/work/tools/alsa-file.conf
        Xvfb :98 -screen 0 640x900x24 >build/headless-test/audio-xvfb.log 2>&1 &
        xvfb_pid=$!
        trap '\''kill "$emulator_pid" "$xvfb_pid" 2>/dev/null || true'\'' EXIT
        sleep 0.2
        /usr/games/desmume-cli --spu-mode=1 nds_granulator.nds \
            >build/headless-test/audio-emulator.log 2>&1 &
        emulator_pid=$!

        window=""
        for _ in $(seq 1 80); do
            window=$(xdotool search --onlyvisible --name "DeSmuME" 2>/dev/null | head -n 1 || true)
            if [ -n "$window" ]; then break; fi
            sleep 0.02
        done
        if [ -z "$window" ]; then
            echo "DeSmuME did not create a visible window" >&2
            exit 1
        fi

        # Let the automatic opening burst complete and its scheduled Freeze
        # engage, then explicitly unfreeze before testing a manual burst.
        sleep 2
        xdotool windowfocus --sync "$window"
        xdotool keydown q
        sleep 0.05
        xdotool keyup q
        sleep 0.2
        for _ in 1 2 3 4; do
            xdotool keydown z
            sleep 0.02
            xdotool keyup z
            sleep 0.03
        done
        sleep 2
        kill "$emulator_pid"
        wait "$emulator_pid" 2>/dev/null || true

        perl -e '\''
            open my $file, "<:raw", "build/headless-test/audio.raw" or die $!;
            my ($bytes, $nonzero, $peak) = (0, 0, 0);
            while (read($file, my $data, 1048576)) {
                for (unpack("s<*", $data)) {
                    my $absolute = abs($_);
                    $peak = $absolute if $absolute > $peak;
                    $nonzero++ if $absolute > 8;
                }
                $bytes += length($data);
            }
            print "Captured $bytes bytes; nonzero samples: $nonzero; peak: $peak\n";
            exit($peak > 64 ? 0 : 1);
        '\''
    '

printf 'Headless audio stream test passed. Logs: %s\n' "$artifact_dir"
